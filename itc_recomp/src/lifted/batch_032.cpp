// Lift sweep batch 032 (docs/archived_docs/loops/lift-sweep.md): written by
// itc_recomp/tools/lift.py from generated/. Don't edit it by hand: run the
// tool again.

#include "lifted/entries.h"
#include "lifted/functions.h"
#include "lifted/names.h"
#include "lifted/sdk.h"

#include "base/flags.h"
#include "base/log.h"

#include <bit>
#include <cstdlib>

#include "helpers/clock.h"

ITC_FLAG_BOOL(native_lifted_032, true, "ITC",
              "Run lift sweep batch 032's functions as lifted C++ (src/lifted/, "
              "docs/archived_docs/loops/lift-sweep.md) instead of the recompiled ones.");

// A call by address or an import passes every argument register and its
// return address and r31 (the per-object recorder's pairing key reads it).
#define LIFTED_ARGS(lr, r31) \
  lifted::Args { r1, r13, {r3, r4, r5, r6, r7, r8, r9, r10}, \
                 {f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13}, {}, uint32_t(lr), \
                 uint32_t(r31) }

namespace lifted {

// sub_82114128 game::Progress::Restart: lifted from generated/ by lift.py.
uint64_t f82114128(uint64_t r1, uint64_t r13, uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_82114128 (lifted)");
  uint64_t r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r22 = 0, r23 = 0, r24 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e70
  // (left out: dead in C++)
  // (left out: dead in C++)
  // lis r12,-2
  r12 = uint64_t(int64_t(-131072));
  // ori r12,r12,32160
  r12 = r12 | 32160;
  // bl 0x825a9934
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwux r1,r1,r12
  ea = uint32_t(r1) + uint32_t(r12);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // mr r31,r3
  r31 = r3;
  // lis r5,1
  r5 = uint64_t(int64_t(65536));
  // addi r29,r31,6120
  r29 = uint64_t(int64_t(int64_t(r31) + 6120));
  // ori r5,r5,33076
  r5 = r5 | 33076;
  // addi r3,r1,208
  r3 = uint64_t(int64_t(int64_t(r1) + 208));
  // mr r4,r29
  r4 = r29;
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x8211415C, r31)); r3 = o.r3; f1 = o.f1; }
  // addis r28,r31,2
  r28 = uint64_t(int64_t(int64_t(r31) + 131072));
  // addi r3,r1,144
  r3 = uint64_t(int64_t(int64_t(r1) + 144));
  // addi r28,r28,-26320
  r28 = uint64_t(int64_t(int64_t(r28) + -26320));
  // li r5,60
  r5 = uint64_t(int64_t(60));
  // mr r4,r28
  r4 = r28;
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x82114174, r31)); r3 = o.r3; f1 = o.f1; }
  // addis r27,r31,2
  r27 = uint64_t(int64_t(int64_t(r31) + 131072));
  // addi r3,r1,112
  r3 = uint64_t(int64_t(int64_t(r1) + 112));
  // addi r27,r27,-26200
  r27 = uint64_t(int64_t(int64_t(r27) + -26200));
  // li r5,28
  r5 = uint64_t(int64_t(28));
  // mr r4,r27
  r4 = r27;
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x8211418C, r31)); r3 = o.r3; f1 = o.f1; }
  // addis r26,r31,2
  r26 = uint64_t(int64_t(int64_t(r31) + 131072));
  // addi r3,r1,80
  r3 = uint64_t(int64_t(int64_t(r1) + 80));
  // addi r26,r26,-26172
  r26 = uint64_t(int64_t(int64_t(r26) + -26172));
  // li r5,28
  r5 = uint64_t(int64_t(28));
  // mr r4,r26
  r4 = r26;
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x821141A4, r31)); r3 = o.r3; f1 = o.f1; }
  // addis r30,r31,2
  r30 = uint64_t(int64_t(int64_t(r31) + 131072));
  // mr r3,r31
  r3 = r31;
  // lwz r25,6116(r31)
  r25 = guest::LoadU32(uint32_t(r31) + 6116);
  // addi r30,r30,-26332
  r30 = uint64_t(int64_t(int64_t(r30) + -26332));
  // lwz r24,0(r30)
  r24 = guest::LoadU32(uint32_t(r30) + 0);
  // lwz r23,4(r30)
  r23 = guest::LoadU32(uint32_t(r30) + 4);
  // lwz r22,8(r30)
  r22 = guest::LoadU32(uint32_t(r30) + 8);
  // bl 0x82113bd8
  // (left out: dead in C++)
  { const lifted::Result o = game::Progress::Clear(LIFTED_ARGS(0x821141C4, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r3,r31
  r3 = r31;
  // bl 0x82113e60
  // (left out: dead in C++)
  { const lifted::Result o = game::Progress::SetDefaults(LIFTED_ARGS(0x821141CC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // lis r5,1
  r5 = uint64_t(int64_t(65536));
  // addi r4,r1,208
  r4 = uint64_t(int64_t(int64_t(r1) + 208));
  // ori r5,r5,33076
  r5 = r5 | 33076;
  // mr r3,r29
  r3 = r29;
  // stw r11,4(r31)
  guest::StoreU32(uint32_t(r31) + 4, uint32_t(r11));
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x821141E8, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r4,r1,144
  r4 = uint64_t(int64_t(int64_t(r1) + 144));
  // li r5,60
  r5 = uint64_t(int64_t(60));
  // mr r3,r28
  r3 = r28;
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x821141F8, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r4,r1,112
  r4 = uint64_t(int64_t(int64_t(r1) + 112));
  // li r5,28
  r5 = uint64_t(int64_t(28));
  // mr r3,r27
  r3 = r27;
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x82114208, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // li r5,28
  r5 = uint64_t(int64_t(28));
  // mr r3,r26
  r3 = r26;
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x82114218, r31)); r3 = o.r3; f1 = o.f1; }
  // addis r11,r31,2
  r11 = uint64_t(int64_t(int64_t(r31) + 131072));
  // stw r25,6116(r31)
  guest::StoreU32(uint32_t(r31) + 6116, uint32_t(r25));
  // addi r11,r11,-21224
  r11 = uint64_t(int64_t(int64_t(r11) + -21224));
  // stw r24,0(r30)
  guest::StoreU32(uint32_t(r30) + 0, uint32_t(r24));
  // stw r23,4(r30)
  guest::StoreU32(uint32_t(r30) + 4, uint32_t(r23));
  // stw r22,8(r30)
  guest::StoreU32(uint32_t(r30) + 8, uint32_t(r22));
  // lwz r10,0(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 0);
  // ori r10,r10,1
  r10 = r10 | 1;
  // stw r10,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r10));
  // rotlwi r10,r10,0
  r10 = __builtin_rotateleft32(uint32_t(r10), 0);
  // ori r10,r10,2
  r10 = r10 | 2;
  // stw r10,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r10));
  // rotlwi r10,r10,0
  r10 = __builtin_rotateleft32(uint32_t(r10), 0);
  // ori r10,r10,4
  r10 = r10 | 4;
  // stw r10,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r10));
  // rotlwi r10,r10,0
  r10 = __builtin_rotateleft32(uint32_t(r10), 0);
  // ori r10,r10,8
  r10 = r10 | 8;
  // stw r10,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r10));
  // lwz r1,0(r1)
  r1 = guest::LoadU32(uint32_t(r1) + 0);
  // b 0x825a6ec0
  // (left out: dead in C++)
  return r3;
}

// sub_8246AEE0: lifted from generated/ by lift.py.
lifted::Result f8246AEE0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r7, uint64_t r8, uint64_t r10, double f1, double f2, double f3, double f4, double f5, double f6, double f7, double f8, double f9, double f10, double f11, double f12, double f13) {
  ITC_NATIVE_RUNNING("sub_8246AEE0 (lifted)");
  uint64_t r4 = 0, r5 = 0, r6 = 0, r9 = 0, r11 = 0, r12 = 0, r24 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0;
  lifted::Cr cr6;
  uint8_t ca = 0, so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e78
  // (left out: dead in C++)
  // (left out: dead in C++)
  // addi r31,r1,-160
  r31 = uint64_t(int64_t(int64_t(r1) + -160));
  // stwu r1,-160(r1)
  ea = -160 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // mr r9,r3
  r9 = r3;
  // lbz r3,56(r9)
  r3 = guest::LoadU8(uint32_t(r9) + 56);
  // rotlwi r11,r3,1
  r11 = __builtin_rotateleft32(uint32_t(r3), 1);
  // add r11,r3,r11
  r11 = r3 + r11;
  // rlwinm r11,r11,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 2) & 0xFFFFFFFC;
  // neg r11,r11
  r11 = uint64_t(int64_t(static_cast<int64_t>(-r11)));
  // rlwinm r12,r11,0,0,27
  r12 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 0) & 0xFFFFFFF0;
  // bl 0x825a9934
  // (left out: dead in C++)
  // (left out: dead in C++)
  // lwz r11,0(r1)
  r11 = guest::LoadU32(uint32_t(r1) + 0);
  // cmplwi cr6,r3,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r3), 0, so);
  // li r25,1
  r25 = uint64_t(int64_t(1));
  // stwux r11,r1,r12
  ea = uint32_t(r1) + uint32_t(r12);
  guest::StoreU32(ea, uint32_t(r11));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // beq cr6,0x8246b0a0
  if (cr6.eq) goto loc_8246B0A0;
  // lis r11,1398
  r11 = uint64_t(int64_t(91619328));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // ori r24,r11,6641
  r24 = r11 | 6641;
  // lis r11,0
  r11 = uint64_t(int64_t(0));
  // addi r10,r9,64
  r10 = uint64_t(int64_t(int64_t(r9) + 64));
  // addi r8,r4,4
  r8 = uint64_t(int64_t(int64_t(r4) + 4));
  // addi r29,r9,254
  r29 = uint64_t(int64_t(int64_t(r9) + 254));
  // mr r30,r3
  r30 = r3;
  // ori r27,r11,48000
  r27 = r11 | 48000;
loc_8246AF4C:
  // lwz r6,-4(r10)
  r6 = guest::LoadU32(uint32_t(r10) + -4);
  // li r26,3968
  r26 = uint64_t(int64_t(3968));
  // lwz r11,192(r9)
  r11 = guest::LoadU32(uint32_t(r9) + 192);
  // mullw r11,r6,r11
  r11 = uint64_t(int64_t(int64_t(int32_t(r6)) * int64_t(int32_t(r11))));
  // rlwinm r11,r11,8,0,23
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 8) & 0xFFFFFF00;
  // mulhwu r11,r11,r24
  r11 = (uint64_t(uint32_t(r11)) * uint64_t(uint32_t(r24))) >> 32;
  // rlwinm r11,r11,22,10,31
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 22) & 0x3FFFFF;
  // addi r6,r11,16
  r6 = uint64_t(int64_t(int64_t(r11) + 16));
  // sth r6,0(r29)
  guest::StoreU16(uint32_t(r29) + 0, uint16_t(r6));
  // lbz r6,0(r10)
  r6 = guest::LoadU8(uint32_t(r10) + 0);
  // cmplwi cr6,r6,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r6), 1, so);
  // beq cr6,0x8246af80
  if (cr6.eq) goto loc_8246AF80;
  // li r26,1920
  r26 = uint64_t(int64_t(1920));
loc_8246AF80:
  // lbz r5,1(r10)
  r5 = guest::LoadU8(uint32_t(r10) + 1);
  // cmplwi cr6,r5,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r5), 0, so);
  // bne cr6,0x8246af94
  if (!cr6.eq) goto loc_8246AF94;
  // li r11,8
  r11 = uint64_t(int64_t(8));
  // b 0x8246aff8
  goto loc_8246AFF8;
loc_8246AF94:
  // addi r11,r11,127
  r11 = uint64_t(int64_t(int64_t(r11) + 127));
  // rlwinm r11,r11,25,7,31
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 25) & 0x1FFFFFF;
  // addi r6,r11,-1
  r6 = uint64_t(int64_t(int64_t(r11) + -1));
  // rlwinm r28,r11,7,0,24
  r28 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 7) & 0xFFFFFF80;
  // and r6,r6,r11
  r6 = r6 & r11;
  // cmplwi cr6,r6,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r6), 0, so);
  // beq cr6,0x8246afbc
  if (cr6.eq) goto loc_8246AFBC;
  // cntlzw r11,r11
  r11 = uint32_t(r11) == 0 ? 32 : __builtin_clz(uint32_t(r11));
  // subfic r11,r11,32
  ca = uint32_t(r11) <= 32;
  r11 = static_cast<uint64_t>(32) - r11;
  // slw r11,r25,r11
  r11 = uint8_t(r11) & 0x20 ? 0 : (uint32_t(r25) << (uint8_t(r11) & 0x3F));
loc_8246AFBC:
  // cmplwi cr6,r11,2
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 2, so);
  // bge cr6,0x8246afcc
  if (!cr6.lt) goto loc_8246AFCC;
  // li r11,2
  r11 = uint64_t(int64_t(2));
  // b 0x8246afd8
  goto loc_8246AFD8;
loc_8246AFCC:
  // cmplwi cr6,r11,8
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 8, so);
  // ble cr6,0x8246afd8
  if (!cr6.gt) goto loc_8246AFD8;
  // li r11,8
  r11 = uint64_t(int64_t(8));
loc_8246AFD8:
  // rlwinm r6,r11,7,0,24
  r6 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 7) & 0xFFFFFF80;
  // cmplwi cr6,r5,255
  cr6 = lifted::Compare<uint32_t>(uint32_t(r5), 255, so);
  // add r6,r6,r28
  r6 = r6 + r28;
  // beq cr6,0x8246aff0
  if (cr6.eq) goto loc_8246AFF0;
  // rlwinm r5,r5,7,0,24
  r5 = __builtin_rotateleft64(uint32_t(r5) | (r5 << 32), 7) & 0xFFFFFF80;
  // add r6,r5,r6
  r6 = r5 + r6;
loc_8246AFF0:
  // cmplw cr6,r6,r26
  cr6 = lifted::Compare<uint32_t>(uint32_t(r6), uint32_t(r26), so);
  // ble cr6,0x8246affc
  if (!cr6.gt) goto loc_8246AFFC;
loc_8246AFF8:
  // mr r6,r26
  r6 = r26;
loc_8246AFFC:
  // lwz r5,-4(r10)
  r5 = guest::LoadU32(uint32_t(r10) + -4);
  // addi r30,r30,-1
  r30 = uint64_t(int64_t(int64_t(r30) + -1));
  // addi r29,r29,2
  r29 = uint64_t(int64_t(int64_t(r29) + 2));
  // cmplwi cr6,r30,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r30), 0, so);
  // stw r5,-4(r8)
  guest::StoreU32(uint32_t(r8) + -4, uint32_t(r5));
  // lbz r5,0(r10)
  r5 = guest::LoadU8(uint32_t(r10) + 0);
  // stb r11,5(r8)
  guest::StoreU8(uint32_t(r8) + 5, uint8_t(r11));
  // stw r6,0(r8)
  guest::StoreU32(uint32_t(r8) + 0, uint32_t(r6));
  // stb r5,4(r8)
  guest::StoreU8(uint32_t(r8) + 4, uint8_t(r5));
  // addi r8,r8,12
  r8 = uint64_t(int64_t(int64_t(r8) + 12));
  // lwz r11,188(r9)
  r11 = guest::LoadU32(uint32_t(r9) + 188);
  // lbz r6,252(r9)
  r6 = guest::LoadU8(uint32_t(r9) + 252);
  // add r11,r7,r11
  r11 = r7 + r11;
  // stw r6,84(r11)
  guest::StoreU32(uint32_t(r11) + 84, uint32_t(r6));
  // lfs f0,116(r9)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r9) + 116);
  f0 = double(temp.f32);
  // lwz r6,-4(r10)
  r6 = guest::LoadU32(uint32_t(r10) + -4);
  // lwz r11,188(r9)
  r11 = guest::LoadU32(uint32_t(r9) + 188);
  // lbz r5,0(r10)
  r5 = guest::LoadU8(uint32_t(r10) + 0);
  // addi r10,r10,8
  r10 = uint64_t(int64_t(int64_t(r10) + 8));
  // add r11,r7,r11
  r11 = r7 + r11;
  // std r6,80(r31)
  guest::StoreU64(uint32_t(r31) + 80, r6);
  // addi r28,r11,16
  r28 = uint64_t(int64_t(int64_t(r11) + 16));
  // lwz r6,80(r11)
  r6 = guest::LoadU32(uint32_t(r11) + 80);
  // stb r25,12(r11)
  guest::StoreU8(uint32_t(r11) + 12, uint8_t(r25));
  // ori r6,r6,1
  r6 = r6 | 1;
  // stb r5,13(r11)
  guest::StoreU8(uint32_t(r11) + 13, uint8_t(r5));
  // stw r6,80(r11)
  guest::StoreU32(uint32_t(r11) + 80, uint32_t(r6));
  // lfd f13,80(r31)
  f13 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r31) + 80)));
  // fcfid f13,f13
  f13 = double(std::bit_cast<int64_t>(f13));
  // frsp f13,f13
  f13 = double(float(f13));
  // fmuls f0,f13,f0
  f0 = double(float(f13 * f0));
  // fctidz f0,f0
  f0 = std::bit_cast<double>(uint64_t(int64_t(std::isnan(f0) ? int64_t(0x8000000000000000ULL) : (f0 > double(LLONG_MAX)) ? LLONG_MAX : simde_mm_cvttsd_si64(simde_mm_load_sd(&f0)))));
  // stfiwx f0,0,r28
  guest::StoreU32(uint32_t(r28), uint32_t(std::bit_cast<uint64_t>(f0)));
  // lwz r11,188(r9)
  r11 = guest::LoadU32(uint32_t(r9) + 188);
  // add r11,r7,r11
  r11 = r7 + r11;
  // addi r7,r7,88
  r7 = uint64_t(int64_t(int64_t(r7) + 88));
  // lwz r6,80(r11)
  r6 = guest::LoadU32(uint32_t(r11) + 80);
  // stw r27,32(r11)
  guest::StoreU32(uint32_t(r11) + 32, uint32_t(r27));
  // ori r6,r6,2
  r6 = r6 | 2;
  // stw r6,80(r11)
  guest::StoreU32(uint32_t(r11) + 80, uint32_t(r6));
  // bne cr6,0x8246af4c
  if (!cr6.eq) goto loc_8246AF4C;
loc_8246B0A0:
  // lbz r11,252(r9)
  r11 = guest::LoadU8(uint32_t(r9) + 252);
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // rlwinm r11,r11,0,30,30
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 0) & 0x2;
  // cmplwi cr6,r11,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  // beq cr6,0x8246b0b8
  if (cr6.eq) goto loc_8246B0B8;
  // mr r5,r25
  r5 = r25;
loc_8246B0B8:
  // addi r6,r9,184
  r6 = uint64_t(int64_t(int64_t(r9) + 184));
  // bl 0x8245c650
  // (left out: dead in C++)
  { const lifted::Result o = game::XmaObject::Create(LIFTED_ARGS(0x8246B0C0, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r1,r31,160
  r1 = uint64_t(int64_t(int64_t(r31) + 160));
  // b 0x825a6ec8
  // (left out: dead in C++)
  return {r3, f1};
}

lifted::Result e82114128(const lifted::Args& a) {
  return {f82114128(a.r1, a.r13, a.r[0]), a.f[0]};
}

lifted::Result e8246AEE0(const lifted::Args& a) {
  return f8246AEE0(a.r1, a.r13, a.r[0], a.r[4], a.r[5], a.r[7], a.f[0], a.f[1], a.f[2], a.f[3], a.f[4], a.f[5], a.f[6], a.f[7], a.f[8], a.f[9], a.f[10], a.f[11], a.f[12]);
}

namespace {

const Registration kEntries[] = {
    {0x82114128, e82114128},
    {0x8246AEE0, e8246AEE0},
};

const bool kRegistered =
    (Register(kEntries, std::size(kEntries), &ITC_FLAG(native_lifted_032)), true);

}  // namespace

}  // namespace lifted
