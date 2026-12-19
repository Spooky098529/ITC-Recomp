// Lift sweep batch 043 (docs/archived_docs/loops/lift-sweep.md): written by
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

ITC_FLAG_BOOL(native_lifted_043, true, "ITC",
              "Run lift sweep batch 043's functions as lifted C++ (src/lifted/, "
              "docs/archived_docs/loops/lift-sweep.md) instead of the recompiled ones.");

// A call by address or an import passes every argument register and its
// return address and r31 (the per-object recorder's pairing key reads it).
#define LIFTED_ARGS(lr, r31) \
  lifted::Args { r1, r13, {r3, r4, r5, r6, r7, r8, r9, r10}, \
                 {f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13}, {}, uint32_t(lr), \
                 uint32_t(r31) }

namespace lifted {

// sub_822905C0 game::Replays::Delete: lifted from generated/ by lift.py.
lifted::Result f822905C0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, double f1) {
  ITC_NATIVE_RUNNING("sub_822905C0 (lifted)");
  uint64_t r9 = 0, r10 = 0, r11 = 0, r12 = 0, r31 = 0;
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
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // li r10,0
  r10 = uint64_t(int64_t(0));
  // lwz r11,25072(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 25072);
  // lwz r9,20(r11)
  r9 = guest::LoadU32(uint32_t(r11) + 20);
  // cmpwi r9,0
  cr0 = lifted::Compare<int32_t>(int32_t(r9), 0, so);
  // ble 0x82290608
  if (!cr0.gt) goto loc_82290608;
  // lwz r31,16(r11)
  r31 = guest::LoadU32(uint32_t(r11) + 16);
loc_822905EC:
  // lwz r11,300(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 300);
  // cmpw cr6,r3,r11
  cr6 = lifted::Compare<int32_t>(int32_t(r3), int32_t(r11), so);
  // beq cr6,0x82290620
  if (cr6.eq) goto loc_82290620;
  // addi r10,r10,1
  r10 = uint64_t(int64_t(int64_t(r10) + 1));
  // addi r31,r31,304
  r31 = uint64_t(int64_t(int64_t(r31) + 304));
  // cmpw cr6,r10,r9
  cr6 = lifted::Compare<int32_t>(int32_t(r10), int32_t(r9), so);
  // blt cr6,0x822905ec
  if (cr6.lt) goto loc_822905EC;
loc_82290608:
  // li r3,0
  r3 = uint64_t(int64_t(0));
loc_8229060C:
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
loc_82290620:
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // lwz r3,-21596(r11)
  r3 = guest::LoadU32(uint32_t(r11) + -21596);
  // bl 0x8228f780
  // (left out: dead in C++)
  { const lifted::Result o = game::SaveSlots::OfController(LIFTED_ARGS(0x8229062C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r5,r31
  r5 = r31;
  // addi r4,r31,42
  r4 = uint64_t(int64_t(int64_t(r31) + 42));
  // bl 0x820a0580
  // (left out: dead in C++)
  { const lifted::Result o = game::SaveInterface::Delete(r1, r13, r3, r4, r5, r6, r7, r8, r9, r10); r3 = o.r3; f1 = o.f1; }
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // b 0x8229060c
  goto loc_8229060C;
}

// sub_820A0580 game::SaveInterface::Delete: lifted from generated/ by lift.py.
lifted::Result f820A0580(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10) {
  ITC_NATIVE_RUNNING("sub_820A0580 (lifted)");
  uint64_t r11 = 0, r12 = 0, r29 = 0, r30 = 0, r31 = 0, ctr = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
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
  // mr r30,r4
  r30 = r4;
  // mr r29,r5
  r29 = r5;
  // lwz r3,-9072(r11)
  r3 = guest::LoadU32(uint32_t(r11) + -9072);
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,12(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 12);
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x820A05B0, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // mr r6,r29
  r6 = r29;
  // mr r5,r30
  r5 = r30;
  // mr r4,r31
  r4 = r31;
  // lwz r11,68(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 68);
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x820A05CC, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // b 0x825a6edc
  // (left out: dead in C++)
  return {r3, f1};
}

lifted::Result e822905C0(const lifted::Args& a) {
  return f822905C0(a.r1, a.r13, a.r[0], a.r[1], a.r[2], a.r[3], a.r[4], a.r[5], a.f[0]);
}

lifted::Result e820A0580(const lifted::Args& a) {
  return f820A0580(a.r1, a.r13, a.r[0], a.r[1], a.r[2], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7]);
}

namespace {

const Registration kEntries[] = {
    {0x822905C0, e822905C0},
    {0x820A0580, e820A0580},
};

const bool kRegistered =
    (Register(kEntries, std::size(kEntries), &ITC_FLAG(native_lifted_043)), true);

}  // namespace

}  // namespace lifted
