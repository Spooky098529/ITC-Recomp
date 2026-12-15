// The screen object's two vertex arrays (the fan at +96, the rings at
// +76136; 20 bytes a vertex: x, y, the color, u, v) are host order, like
// the billboards' ring: their only other reader is the renderer's inline
// draw, which reads every DrawVerticesUP vertex in host order
// (src/native/passes.cpp). The lifted functions that wrote or read them,
// made native over their dispatch entries: ScreenObject::BuildFan
// (sub_8212F148), the fan's texture coordinates (sub_8212F538) and the
// rings' (sub_82130618). Each body is its lifted body
// (src/lifted/batch_*.cpp before it was taken out, written by
// tools/lift.py from generated/) step for step, with the same calls and
// registers, and only the vertex arrays' accesses changed to host order.
// Everything else (the stack frames, the object's other fields, the fan's
// offsets at +60100) stays as the lifted body has it.
//
// BuildFan runs at each screen object's set-up (ScreenObject::Init, at the
// race's); the other two from ScreenObject::Record (record.cpp) while the
// fan or the rings are drawn (the player's nitrous, screen-objects.md),
// never seen in play.

#include "screen_objects/screen_objects.h"

#include "hooks/native_entry.h"
#include "lifted/entries.h"
#include "lifted/functions.h"
#include "lifted/lifted.h"
#include "lifted/names.h"
#include "lifted/regs.h"
#include "lifted/sdk.h"
#include "schema/screen_objects.h"

#include "base/log.h"
#include "guest.h"

#include <bit>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#define LIFTED_ARGS(lr, r31)                                                       \
  lifted::Args {                                                                   \
    r1, r13, {r3, r4, r5, r6, r7, r8, r9, r10},                                    \
        {f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13}, {}, uint32_t(lr), \
        uint32_t(r31)                                                              \
  }

namespace screen_objects {

namespace {

// A ring vertex's word (host order).
uint32_t LoadRingWord(uint32_t address) {
  uint32_t v;
  std::memcpy(&v, guest::Pointer(address), 4);
  return v;
}

void StoreRingWord(uint32_t address, uint32_t value) {
  std::memcpy(guest::Pointer(address), &value, 4);
}

// A fan vertex's word (host order).
void StoreFanWord(uint32_t address, uint32_t value) {
  std::memcpy(guest::Pointer(address), &value, 4);
}

}  // namespace

lifted::Result BuildFan(uint64_t r1, uint64_t r13, uint64_t r3, double f1) {
  ITC_NATIVE_RUNNING("sub_8212F148 ScreenObject::BuildFan");
  uint64_t r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0, ctr = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0, f14 = 0.0, f15 = 0.0, f16 = 0.0, f17 = 0.0, f18 = 0.0, f19 = 0.0, f20 = 0.0, f21 = 0.0, f22 = 0.0, f23 = 0.0, f24 = 0.0, f25 = 0.0, f26 = 0.0, f27 = 0.0, f28 = 0.0, f29 = 0.0, f30 = 0.0, f31 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e7c
  // (left out: dead in C++)
  // (left out: dead in C++)
  // addi r12,r1,-64
  r12 = uint64_t(int64_t(int64_t(r1) + -64));
  // bl 0x825a78e0
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-432(r1)
  ea = -432 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // mr r31,r3
  r31 = r3;
  // lis r30,-32255
  r30 = uint64_t(int64_t(-2113863680));
  // lis r3,-32255
  r3 = uint64_t(int64_t(-2113863680));
  // lis r4,-32255
  r4 = uint64_t(int64_t(-2113863680));
  // lfs f31,7140(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 7140);
  f31 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lwz r10,12(r31)
  r10 = guest::LoadU32(schema::ScreenObject(uint32_t(r31)).height_address());
  // lis r5,-32255
  r5 = uint64_t(int64_t(-2113863680));
  // lis r6,-32256
  r6 = uint64_t(int64_t(-2113929216));
  // lfs f14,-30728(r30)
  temp.u32 = guest::LoadU32(uint32_t(r30) + -30728);
  f14 = double(temp.f32);
  // lis r7,-32255
  r7 = uint64_t(int64_t(-2113863680));
  // lfs f15,-30732(r3)
  temp.u32 = guest::LoadU32(uint32_t(r3) + -30732);
  f15 = double(temp.f32);
  // lis r8,-32256
  r8 = uint64_t(int64_t(-2113929216));
  // lfs f19,-30736(r4)
  temp.u32 = guest::LoadU32(uint32_t(r4) + -30736);
  f19 = double(temp.f32);
  // lfs f23,2612(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2612);
  f23 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // std r10,88(r1)
  guest::StoreU64(uint32_t(r1) + 88, r10);
  // lis r9,-32256
  r9 = uint64_t(int64_t(-2113929216));
  // lis r10,-32256
  r10 = uint64_t(int64_t(-2113929216));
  // lfs f25,7144(r6)
  temp.u32 = guest::LoadU32(uint32_t(r6) + 7144);
  f25 = double(temp.f32);
  // addis r26,r31,1
  r26 = uint64_t(int64_t(int64_t(r31) + 65536));
  // lfs f21,-30744(r7)
  temp.u32 = guest::LoadU32(uint32_t(r7) + -30744);
  f21 = double(temp.f32);
  // addis r29,r31,1
  r29 = uint64_t(int64_t(int64_t(r31) + 65536));
  // lfs f26,2608(r8)
  temp.u32 = guest::LoadU32(uint32_t(r8) + 2608);
  f26 = double(temp.f32);
  // lfs f18,9572(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 9572);
  f18 = double(temp.f32);
  // lis r11,32767
  r11 = uint64_t(int64_t(2147418112));
  // addis r25,r31,1
  r25 = uint64_t(int64_t(int64_t(r31) + 65536));
  // lfs f17,11316(r9)
  temp.u32 = guest::LoadU32(uint32_t(r9) + 11316);
  f17 = double(temp.f32);
  // ori r28,r11,65535
  r28 = r11 | 65535;
  // lwz r11,8(r31)
  r11 = guest::LoadU32(schema::ScreenObject(uint32_t(r31)).width_address());
  // lfs f22,11552(r10)
  temp.u32 = guest::LoadU32(uint32_t(r10) + 11552);
  f22 = double(temp.f32);
  // fmr f28,f23
  f28 = f23;
  // lfs f20,-30740(r5)
  temp.u32 = guest::LoadU32(uint32_t(r5) + -30740);
  f20 = double(temp.f32);
  // fmr f24,f18
  f24 = f18;
  // stfs f31,208(r1)
  temp.f32 = float(f31);
  guest::StoreU32(uint32_t(r1) + 208, temp.u32);
  // addi r26,r26,10568
  r26 = uint64_t(int64_t(int64_t(r26) + 10568));
  // stfs f31,204(r1)
  temp.f32 = float(f31);
  guest::StoreU32(uint32_t(r1) + 204, temp.u32);
  // addi r29,r29,-5440
  r29 = uint64_t(int64_t(int64_t(r29) + -5440));
  // std r11,96(r1)
  guest::StoreU64(uint32_t(r1) + 96, r11);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stw r28,200(r1)
  guest::StoreU32(uint32_t(r1) + 200, uint32_t(r28));
  // addi r25,r25,10564
  r25 = uint64_t(int64_t(int64_t(r25) + 10564));
  // lfs f27,-30748(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -30748);
  f27 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f16,-30752(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -30752);
  f16 = double(temp.f32);
  // lfd f13,88(r1)
  f13 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 88)));
  // fcfid f13,f13
  f13 = double(std::bit_cast<int64_t>(f13));
  // lfd f0,96(r1)
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 96)));
  // frsp f13,f13
  f13 = double(float(f13));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // lfs f29,100(r1)
  temp.u32 = guest::LoadU32(uint32_t(r1) + 100);
  f29 = double(temp.f32);
  // frsp f0,f0
  f0 = double(float(f0));
  // fmuls f12,f0,f31
  f12 = double(float(f0 * f31));
  // stfs f12,192(r1)
  temp.f32 = float(f12);
  guest::StoreU32(uint32_t(r1) + 192, temp.u32);
  // fmuls f12,f13,f31
  f12 = double(float(f13 * f31));
  // stfs f12,196(r1)
  temp.f32 = float(f12);
  guest::StoreU32(uint32_t(r1) + 196, temp.u32);
  // fmuls f12,f0,f27
  f12 = double(float(f0 * f27));
  // stfs f12,96(r1)
  temp.f32 = float(f12);
  guest::StoreU32(uint32_t(r1) + 96, temp.u32);
  // fmuls f13,f13,f27
  f13 = double(float(f13 * f27));
  // stfs f13,88(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + 88, temp.u32);
  // lfs f30,96(r1)
  temp.u32 = guest::LoadU32(uint32_t(r1) + 96);
  f30 = double(temp.f32);
loc_8212F254:
  // lwz r10,0(r29)
  r10 = guest::LoadU32(schema::ScreenObject(uint32_t(r29) - 60096).fan_vertex_count_address());
  // addi r9,r1,192
  r9 = uint64_t(int64_t(int64_t(r1) + 192));
  // li r11,5
  r11 = uint64_t(int64_t(5));
  // mulli r10,r10,20
  r10 = uint64_t(int64_t(static_cast<int64_t>(r10 * static_cast<uint64_t>(20))));
  // add r10,r10,r31
  r10 = r10 + r31;
  // addi r10,r10,96
  r10 = uint64_t(int64_t(int64_t(r10) + 96));
  // mtctr r11
  ctr = r11;
loc_8212F270:
  // lwz r11,0(r9)
  r11 = guest::LoadU32(uint32_t(r9) + 0);
  // addi r9,r9,4
  r9 = uint64_t(int64_t(int64_t(r9) + 4));
  // stw r11,0(r10)
  StoreFanWord(uint32_t(r10), uint32_t(r11));
  // addi r10,r10,4
  r10 = uint64_t(int64_t(int64_t(r10) + 4));
  // bdnz 0x8212f270
  --ctr;
  if (uint32_t(ctr) != 0) goto loc_8212F270;
  // fsubs f0,f24,f18
  lifted::ScalarFloatMode();
  f0 = double(float(f24 - f18));
  // addi r10,r1,80
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  // lwz r11,0(r29)
  r11 = guest::LoadU32(schema::ScreenObject(uint32_t(r29) - 60096).fan_vertex_count_address());
  // li r30,1
  r30 = uint64_t(int64_t(1));
  // addi r11,r11,1
  r11 = uint64_t(int64_t(int64_t(r11) + 1));
  // stw r11,0(r29)
  guest::StoreU32(schema::ScreenObject(uint32_t(r29) - 60096).fan_vertex_count_address(), uint32_t(r11));
  // fmuls f0,f0,f16
  f0 = double(float(f0 * f16));
  // fctidz f0,f0
  f0 = std::bit_cast<double>(uint64_t(int64_t(std::isnan(f0) ? int64_t(0x8000000000000000ULL) : (f0 > double(LLONG_MAX)) ? LLONG_MAX : simde_mm_cvttsd_si64(simde_mm_load_sd(&f0)))));
  // stfiwx f0,0,r10
  guest::StoreU32(uint32_t(r10), uint32_t(std::bit_cast<uint64_t>(f0)));
  // lwz r11,80(r1)
  r11 = guest::LoadU32(uint32_t(r1) + 80);
  // rlwinm r11,r11,3,0,28
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 3) & 0xFFFFFFF8;
  // subf r27,r11,r31
  r27 = r31 - r11;
loc_8212F2B4:
  // fcmpu cr6,f24,f18
  lifted::ScalarFloatMode();
  cr6 = lifted::CompareFloat(f24, f18);
  // blt cr6,0x8212f324
  if (cr6.lt) goto loc_8212F324;
  // fcmpu cr6,f24,f22
  cr6 = lifted::CompareFloat(f24, f22);
  // bge cr6,0x8212f324
  if (!cr6.lt) goto loc_8212F324;
  // fcmpu cr6,f24,f18
  cr6 = lifted::CompareFloat(f24, f18);
  // bne cr6,0x8212f2d0
  if (!cr6.eq) goto loc_8212F2D0;
  // fmr f28,f17
  f28 = f17;
loc_8212F2D0:
  // extsw r11,r30
  r11 = uint64_t(int64_t(int32_t(r30)));
  // lwz r10,12(r31)
  r10 = guest::LoadU32(schema::ScreenObject(uint32_t(r31)).height_address());
  // cmpwi cr6,r30,0
  cr6 = lifted::Compare<int32_t>(int32_t(r30), 0, so);
  // fmr f29,f31
  lifted::ScalarFloatMode();
  f29 = f31;
  // std r11,104(r1)
  guest::StoreU64(uint32_t(r1) + 104, r11);
  // std r10,112(r1)
  guest::StoreU64(uint32_t(r1) + 112, r10);
  // lfd f0,104(r1)
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 104)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // lfd f11,112(r1)
  f11 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 112)));
  // fcfid f11,f11
  f11 = double(std::bit_cast<int64_t>(f11));
  // frsp f0,f0
  f0 = double(float(f0));
  // frsp f11,f11
  f11 = double(float(f11));
  // stfs f11,164(r1)
  temp.f32 = float(f11);
  guest::StoreU32(uint32_t(r1) + 164, temp.u32);
  // fsubs f0,f28,f0
  f0 = double(float(f28 - f0));
  // fmuls f11,f0,f12
  f11 = double(float(f0 * f12));
  // stfs f11,160(r1)
  temp.f32 = float(f11);
  guest::StoreU32(uint32_t(r1) + 160, temp.u32);
  // bne cr6,0x8212f3d8
  if (!cr6.eq) goto loc_8212F3D8;
  // fmuls f0,f28,f27
  f0 = double(float(f28 * f27));
  // fsubs f28,f28,f26
  f28 = double(float(f28 - f26));
  // fsubs f30,f0,f31
  f30 = double(float(f0 - f31));
  // b 0x8212f458
  goto loc_8212F458;
loc_8212F324:
  // fcmpu cr6,f24,f22
  lifted::ScalarFloatMode();
  cr6 = lifted::CompareFloat(f24, f22);
  // blt cr6,0x8212f37c
  if (cr6.lt) goto loc_8212F37C;
  // fcmpu cr6,f24,f21
  cr6 = lifted::CompareFloat(f24, f21);
  // bge cr6,0x8212f37c
  if (!cr6.lt) goto loc_8212F37C;
  // fcmpu cr6,f24,f22
  cr6 = lifted::CompareFloat(f24, f22);
  // bne cr6,0x8212f340
  if (!cr6.eq) goto loc_8212F340;
  // fmr f28,f17
  f28 = f17;
loc_8212F340:
  // extsw r11,r30
  r11 = uint64_t(int64_t(int32_t(r30)));
  // stfs f23,160(r1)
  lifted::ScalarFloatMode();
  temp.f32 = float(f23);
  guest::StoreU32(uint32_t(r1) + 160, temp.u32);
  // cmpwi cr6,r30,0
  cr6 = lifted::Compare<int32_t>(int32_t(r30), 0, so);
  // fmr f30,f25
  f30 = f25;
  // std r11,120(r1)
  guest::StoreU64(uint32_t(r1) + 120, r11);
  // lfd f0,120(r1)
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 120)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // frsp f0,f0
  f0 = double(float(f0));
  // fsubs f0,f28,f0
  f0 = double(float(f28 - f0));
  // fmuls f11,f0,f13
  f11 = double(float(f0 * f13));
  // stfs f11,164(r1)
  temp.f32 = float(f11);
  guest::StoreU32(uint32_t(r1) + 164, temp.u32);
  // bne cr6,0x8212f450
  if (!cr6.eq) goto loc_8212F450;
  // fmuls f0,f28,f27
  f0 = double(float(f28 * f27));
  // fsubs f28,f28,f26
  f28 = double(float(f28 - f26));
  // b 0x8212f454
  goto loc_8212F454;
loc_8212F37C:
  // fcmpu cr6,f24,f21
  lifted::ScalarFloatMode();
  cr6 = lifted::CompareFloat(f24, f21);
  // blt cr6,0x8212f3e4
  if (cr6.lt) goto loc_8212F3E4;
  // fcmpu cr6,f24,f20
  cr6 = lifted::CompareFloat(f24, f20);
  // bge cr6,0x8212f3e4
  if (!cr6.lt) goto loc_8212F3E4;
  // fcmpu cr6,f24,f21
  cr6 = lifted::CompareFloat(f24, f21);
  // bne cr6,0x8212f398
  if (!cr6.eq) goto loc_8212F398;
  // fmr f28,f23
  f28 = f23;
loc_8212F398:
  // extsw r11,r30
  r11 = uint64_t(int64_t(int32_t(r30)));
  // stfs f23,164(r1)
  lifted::ScalarFloatMode();
  temp.f32 = float(f23);
  guest::StoreU32(uint32_t(r1) + 164, temp.u32);
  // cmpwi cr6,r30,0
  cr6 = lifted::Compare<int32_t>(int32_t(r30), 0, so);
  // fmr f29,f25
  f29 = f25;
  // std r11,128(r1)
  guest::StoreU64(uint32_t(r1) + 128, r11);
  // lfd f0,128(r1)
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 128)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // frsp f0,f0
  f0 = double(float(f0));
  // fadds f0,f0,f28
  f0 = double(float(f0 + f28));
  // fmuls f11,f0,f12
  f11 = double(float(f0 * f12));
  // stfs f11,160(r1)
  temp.f32 = float(f11);
  guest::StoreU32(uint32_t(r1) + 160, temp.u32);
  // bne cr6,0x8212f3d8
  if (!cr6.eq) goto loc_8212F3D8;
  // fmuls f0,f28,f27
  f0 = double(float(f28 * f27));
  // fadds f28,f28,f26
  f28 = double(float(f28 + f26));
  // fsubs f30,f0,f31
  f30 = double(float(f0 - f31));
  // b 0x8212f458
  goto loc_8212F458;
loc_8212F3D8:
  // fmuls f0,f0,f27
  lifted::ScalarFloatMode();
  f0 = double(float(f0 * f27));
  // fsubs f30,f0,f31
  f30 = double(float(f0 - f31));
  // b 0x8212f458
  goto loc_8212F458;
loc_8212F3E4:
  // fcmpu cr6,f24,f20
  lifted::ScalarFloatMode();
  cr6 = lifted::CompareFloat(f24, f20);
  // blt cr6,0x8212f458
  if (cr6.lt) goto loc_8212F458;
  // fcmpu cr6,f24,f19
  cr6 = lifted::CompareFloat(f24, f19);
  // bge cr6,0x8212f458
  if (!cr6.lt) goto loc_8212F458;
  // fcmpu cr6,f24,f20
  cr6 = lifted::CompareFloat(f24, f20);
  // bne cr6,0x8212f400
  if (!cr6.eq) goto loc_8212F400;
  // fmr f28,f23
  f28 = f23;
loc_8212F400:
  // extsw r11,r30
  r11 = uint64_t(int64_t(int32_t(r30)));
  // lwz r10,8(r31)
  r10 = guest::LoadU32(schema::ScreenObject(uint32_t(r31)).width_address());
  // cmpwi cr6,r30,0
  cr6 = lifted::Compare<int32_t>(int32_t(r30), 0, so);
  // fmr f30,f31
  lifted::ScalarFloatMode();
  f30 = f31;
  // std r11,136(r1)
  guest::StoreU64(uint32_t(r1) + 136, r11);
  // std r10,144(r1)
  guest::StoreU64(uint32_t(r1) + 144, r10);
  // lfd f0,136(r1)
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 136)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // lfd f11,144(r1)
  f11 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 144)));
  // fcfid f11,f11
  f11 = double(std::bit_cast<int64_t>(f11));
  // frsp f0,f0
  f0 = double(float(f0));
  // frsp f11,f11
  f11 = double(float(f11));
  // stfs f11,160(r1)
  temp.f32 = float(f11);
  guest::StoreU32(uint32_t(r1) + 160, temp.u32);
  // fadds f0,f0,f28
  f0 = double(float(f0 + f28));
  // fmuls f11,f0,f13
  f11 = double(float(f0 * f13));
  // stfs f11,164(r1)
  temp.f32 = float(f11);
  guest::StoreU32(uint32_t(r1) + 164, temp.u32);
  // bne cr6,0x8212f450
  if (!cr6.eq) goto loc_8212F450;
  // fmuls f0,f28,f27
  f0 = double(float(f28 * f27));
  // fadds f28,f28,f26
  f28 = double(float(f28 + f26));
  // b 0x8212f454
  goto loc_8212F454;
loc_8212F450:
  // fmuls f0,f0,f27
  lifted::ScalarFloatMode();
  f0 = double(float(f0 * f27));
loc_8212F454:
  // fsubs f29,f0,f31
  lifted::ScalarFloatMode();
  f29 = double(float(f0 - f31));
loc_8212F458:
  // lwz r11,0(r25)
  r11 = guest::LoadU32(schema::ScreenObject(uint32_t(r25) - 76100).noise_toggle_address());
  // cmplwi cr6,r11,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  // bne cr6,0x8212f48c
  if (!cr6.eq) goto loc_8212F48C;
  // bl 0x825a9bb8
  // (left out: dead in C++)
  { const lifted::Result o = game::rand_825A9BB8(LIFTED_ARGS(0x8212F468, r31)); r3 = o.r3; f1 = o.f1; }
  // extsw r11,r3
  r11 = uint64_t(int64_t(int32_t(r3)));
  // lfs f13,88(r1)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r1) + 88);
  f13 = double(temp.f32);
  // lfs f12,96(r1)
  temp.u32 = guest::LoadU32(uint32_t(r1) + 96);
  f12 = double(temp.f32);
  // std r11,152(r1)
  guest::StoreU64(uint32_t(r1) + 152, r11);
  // lfd f0,152(r1)
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 152)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // frsp f0,f0
  f0 = double(float(f0));
  // fmsubs f0,f0,f15,f14
  f0 = ((base::Fmadds(f0, f15, -f14)));
  // stfs f0,0(r26)
  temp.f32 = float(f0);
  guest::StoreU32(schema::ScreenObject(uint32_t(r26) - 76104).noise_address(), temp.u32);
loc_8212F48C:
  // lfs f0,0(r26)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(schema::ScreenObject(uint32_t(r26) - 76104).noise_address());
  f0 = double(temp.f32);
  // lwz r11,0(r29)
  r11 = guest::LoadU32(schema::ScreenObject(uint32_t(r29) - 60096).fan_vertex_count_address());
  // fmadds f11,f0,f30,f30
  f11 = ((base::Fmadds(f0, f30, f30)));
  // stw r28,168(r1)
  guest::StoreU32(uint32_t(r1) + 168, uint32_t(r28));
  // fmadds f0,f0,f29,f29
  f0 = ((base::Fmadds(f0, f29, f29)));
  // mulli r11,r11,20
  r11 = uint64_t(int64_t(static_cast<int64_t>(r11 * static_cast<uint64_t>(20))));
  // add r10,r11,r31
  r10 = r11 + r31;
  // addi r9,r1,160
  r9 = uint64_t(int64_t(int64_t(r1) + 160));
  // fadds f11,f11,f31
  f11 = double(float(f11 + f31));
  // li r11,5
  r11 = uint64_t(int64_t(5));
  // fadds f0,f0,f31
  f0 = double(float(f0 + f31));
  // stfs f11,172(r1)
  temp.f32 = float(f11);
  guest::StoreU32(uint32_t(r1) + 172, temp.u32);
  // stfs f0,176(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 176, temp.u32);
  // addi r10,r10,96
  r10 = uint64_t(int64_t(int64_t(r10) + 96));
  // mtctr r11
  ctr = r11;
loc_8212F4C8:
  // lwz r11,0(r9)
  r11 = guest::LoadU32(uint32_t(r9) + 0);
  // addi r9,r9,4
  r9 = uint64_t(int64_t(int64_t(r9) + 4));
  // stw r11,0(r10)
  StoreFanWord(uint32_t(r10), uint32_t(r11));
  // addi r10,r10,4
  r10 = uint64_t(int64_t(int64_t(r10) + 4));
  // bdnz 0x8212f4c8
  --ctr;
  if (uint32_t(ctr) != 0) goto loc_8212F4C8;
  // lwz r11,0(r29)
  r11 = guest::LoadU32(schema::ScreenObject(uint32_t(r29) - 60096).fan_vertex_count_address());
  // cmpwi cr6,r30,0
  cr6 = lifted::Compare<int32_t>(int32_t(r30), 0, so);
  // addi r11,r11,1
  r11 = uint64_t(int64_t(int64_t(r11) + 1));
  // stw r11,0(r29)
  guest::StoreU32(schema::ScreenObject(uint32_t(r29) - 60096).fan_vertex_count_address(), uint32_t(r11));
  // addis r11,r27,1
  r11 = uint64_t(int64_t(int64_t(r27) + 65536));
  // bne cr6,0x8212f4fc
  if (!cr6.eq) goto loc_8212F4FC;
  // addi r11,r11,-5428
  r11 = uint64_t(int64_t(int64_t(r11) + -5428));
  // b 0x8212f500
  goto loc_8212F500;
loc_8212F4FC:
  // addi r11,r11,-5436
  r11 = uint64_t(int64_t(int64_t(r11) + -5436));
loc_8212F500:
  // stfs f29,4(r11)
  lifted::ScalarFloatMode();
  temp.f32 = float(f29);
  guest::StoreU32(uint32_t(r11) + 4, temp.u32);
  // addic. r30,r30,-1
  ca = uint32_t(r30) > 0;
  r30 = uint64_t(int64_t(int64_t(r30) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r30), 0, so);
  // stfs f30,0(r11)
  temp.f32 = float(f30);
  guest::StoreU32(uint32_t(r11) + 0, temp.u32);
  // lwz r11,0(r25)
  r11 = guest::LoadU32(schema::ScreenObject(uint32_t(r25) - 76100).noise_toggle_address());
  // xori r11,r11,1
  r11 = r11 ^ 1;
  // stw r11,0(r25)
  guest::StoreU32(schema::ScreenObject(uint32_t(r25) - 76100).noise_toggle_address(), uint32_t(r11));
  // bge 0x8212f2b4
  if (!cr0.lt) goto loc_8212F2B4;
  // fadds f24,f24,f31
  f24 = double(float(f24 + f31));
  // fcmpu cr6,f24,f19
  cr6 = lifted::CompareFloat(f24, f19);
  // blt cr6,0x8212f254
  if (cr6.lt) goto loc_8212F254;
  // addi r1,r1,432
  r1 = uint64_t(int64_t(int64_t(r1) + 432));
  // addi r12,r1,-64
  r12 = uint64_t(int64_t(int64_t(r1) + -64));
  // bl 0x825a792c
  // (left out: dead in C++)
  // (left out: dead in C++)
  // b 0x825a6ecc
  // (left out: dead in C++)
  return {r3, f1};
}

lifted::Result UpdateFanCoordinates(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, double f1) {
  ITC_NATIVE_RUNNING("sub_8212F538 ScreenObject::UpdateFanCoordinates (probably)");
  uint64_t r9 = 0, r10 = 0, r11 = 0, r12 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0, f28 = 0.0, f29 = 0.0, f30 = 0.0, f31 = 0.0;
  lifted::Cr cr0;
  uint8_t ca = 0, so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e8c
  // (left out: dead in C++)
  // (left out: dead in C++)
  // addi r12,r1,-32
  r12 = uint64_t(int64_t(int64_t(r1) + -32));
  // bl 0x825a7918
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-160(r1)
  ea = -160 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r9,-32256
  r9 = uint64_t(int64_t(-2113929216));
  // fmr f28,f1
  lifted::ScalarFloatMode();
  f28 = f1;
  // lis r10,-32255
  r10 = uint64_t(int64_t(-2113863680));
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // addis r31,r3,1
  r31 = uint64_t(int64_t(int64_t(r3) + 65536));
  // addi r30,r3,112
  r30 = uint64_t(int64_t(int64_t(r3) + 112));
  // lfs f31,7140(r9)
  temp.u32 = guest::LoadU32(uint32_t(r9) + 7140);
  f31 = double(temp.f32);
  // addi r31,r31,-5436
  r31 = uint64_t(int64_t(int64_t(r31) + -5436));
  // lfs f29,-30720(r10)
  temp.u32 = guest::LoadU32(uint32_t(r10) + -30720);
  f29 = double(temp.f32);
  // li r29,720
  r29 = uint64_t(int64_t(720));
  // lfs f30,-30724(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -30724);
  f30 = double(temp.f32);
loc_8212F578:
  // bl 0x825a9bb8
  // (left out: dead in C++)
  { const lifted::Result o = game::rand_825A9BB8(LIFTED_ARGS(0x8212F57C, r31)); r3 = o.r3; f1 = o.f1; }
  // extsw r8,r3
  r8 = uint64_t(int64_t(int32_t(r3)));
  // addi r11,r30,20
  r11 = uint64_t(int64_t(int64_t(r30) + 20));
  // mr r9,r31
  r9 = r31;
  // li r10,2
  r10 = uint64_t(int64_t(2));
  // addi r31,r31,16
  r31 = uint64_t(int64_t(int64_t(r31) + 16));
  // std r8,88(r1)
  guest::StoreU64(uint32_t(r1) + 88, r8);
  // addi r30,r11,40
  r30 = uint64_t(int64_t(int64_t(r11) + 40));
  // lfd f0,88(r1)
  lifted::ScalarFloatMode();
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 88)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // frsp f0,f0
  f0 = double(float(f0));
  // fmsubs f0,f0,f30,f29
  f0 = ((base::Fmadds(f0, f30, -f29)));
  // fmuls f0,f0,f28
  f0 = double(float(f0 * f28));
loc_8212F5AC:
  // ld r8,0(r9)
  r8 = guest::LoadU64(schema::ScreenObject(uint32_t(r9) - 60100).fan_offsets_address());
  // addic. r10,r10,-1
  ca = uint32_t(r10) > 0;
  r10 = uint64_t(int64_t(int64_t(r10) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // addi r9,r9,8
  r9 = uint64_t(int64_t(int64_t(r9) + 8));
  // std r8,80(r1)
  guest::StoreU64(uint32_t(r1) + 80, r8);
  // lfs f13,80(r1)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r1) + 80);
  f13 = double(temp.f32);
  // lfs f12,84(r1)
  temp.u32 = guest::LoadU32(uint32_t(r1) + 84);
  f12 = double(temp.f32);
  // fmadds f13,f13,f0,f13
  f13 = ((base::Fmadds(f13, f0, f13)));
  // fmadds f12,f12,f0,f12
  f12 = ((base::Fmadds(f12, f0, f12)));
  // fadds f13,f13,f31
  f13 = double(float(f13 + f31));
  // stfs f13,-4(r11)
  temp.f32 = float(f13);
  StoreFanWord(uint32_t(r11) - 132 + 96 + 32, temp.u32);
  // fadds f13,f12,f31
  f13 = double(float(f12 + f31));
  // stfs f13,0(r11)
  temp.f32 = float(f13);
  StoreFanWord(uint32_t(r11) - 132 + 96 + 36, temp.u32);
  // addi r11,r11,20
  r11 = uint64_t(int64_t(int64_t(r11) + 20));
  // bne 0x8212f5ac
  if (!cr0.eq) goto loc_8212F5AC;
  // addic. r29,r29,-1
  ca = uint32_t(r29) > 0;
  r29 = uint64_t(int64_t(int64_t(r29) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r29), 0, so);
  // bne 0x8212f578
  if (!cr0.eq) goto loc_8212F578;
  // addi r1,r1,160
  r1 = uint64_t(int64_t(int64_t(r1) + 160));
  // addi r12,r1,-32
  r12 = uint64_t(int64_t(int64_t(r1) + -32));
  // bl 0x825a7964
  // (left out: dead in C++)
  // (left out: dead in C++)
  // b 0x825a6edc
  // (left out: dead in C++)
  return {r3, f1};
}

lifted::Result UpdateRingCoordinates(uint64_t r1, uint64_t r13, uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_82130618 ScreenObject::UpdateRingCoordinates (probably)");
  uint64_t r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r24 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0, f18 = 0.0, f19 = 0.0, f20 = 0.0, f21 = 0.0, f22 = 0.0, f23 = 0.0, f24 = 0.0, f25 = 0.0, f26 = 0.0, f27 = 0.0, f28 = 0.0, f29 = 0.0, f30 = 0.0, f31 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e78
  // (left out: dead in C++)
  // (left out: dead in C++)
  // addi r12,r1,-72
  r12 = uint64_t(int64_t(int64_t(r1) + -72));
  // bl 0x825a78f0
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-336(r1)
  ea = -336 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,1
  r11 = uint64_t(int64_t(65536));
  // mr r26,r3
  r26 = r3;
  // ori r11,r11,62456
  r11 = r11 | 62456;
  // addis r24,r26,2
  r24 = uint64_t(int64_t(int64_t(r26) + 131072));
  // addi r24,r24,-3092
  r24 = uint64_t(int64_t(int64_t(r24) + -3092));
  // lfsx f13,r26,r11
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r26) + uint32_t(r11));
  f13 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f0,-30756(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -30756);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // fmuls f19,f13,f0
  f19 = double(float(f13 * f0));
  // lfs f13,0(r24)
  temp.u32 = guest::LoadU32(schema::ScreenObject(uint32_t(r24) - 127980).end_0_address());
  f13 = double(temp.f32);
  // lfs f0,2608(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2608);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // fadds f0,f13,f0
  f0 = double(float(f13 + f0));
  // stfs f0,0(r24)
  temp.f32 = float(f0);
  guest::StoreU32(schema::ScreenObject(uint32_t(r24) - 127980).end_0_address(), temp.u32);
  // lfs f18,2612(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2612);
  f18 = double(temp.f32);
  // fcmpu cr6,f0,f19
  cr6 = lifted::CompareFloat(f0, f19);
  // ble cr6,0x82130678
  if (!cr6.gt) goto loc_82130678;
  // stfs f18,0(r24)
  temp.f32 = float(f18);
  guest::StoreU32(schema::ScreenObject(uint32_t(r24) - 127980).end_0_address(), temp.u32);
loc_82130678:
  // addis r9,r26,2
  r9 = uint64_t(int64_t(int64_t(r26) + 131072));
  // addi r9,r9,-3084
  r9 = uint64_t(int64_t(int64_t(r9) + -3084));
  // lbz r11,0(r9)
  r11 = guest::LoadU8(schema::ScreenObject(uint32_t(r9) - 127988).end_flag_address());
  // cmplwi r11,0
  cr0 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  // addis r11,r26,2
  r11 = uint64_t(int64_t(int64_t(r26) + 131072));
  // addi r11,r11,-3088
  r11 = uint64_t(int64_t(int64_t(r11) + -3088));
  // lwz r10,0(r11)
  r10 = guest::LoadU32(schema::ScreenObject(uint32_t(r11) - 127984).end_word_address());
  // beq 0x821306a0
  if (cr0.eq) goto loc_821306A0;
  // addi r10,r10,2
  r10 = uint64_t(int64_t(int64_t(r10) + 2));
  // b 0x821306a4
  goto loc_821306A4;
loc_821306A0:
  // addi r10,r10,-2
  r10 = uint64_t(int64_t(int64_t(r10) + -2));
loc_821306A4:
  // stw r10,0(r11)
  guest::StoreU32(schema::ScreenObject(uint32_t(r11) - 127984).end_word_address(), uint32_t(r10));
  // rotlwi r10,r10,0
  r10 = __builtin_rotateleft32(uint32_t(r10), 0);
  // li r25,5
  r25 = uint64_t(int64_t(5));
  // cmpwi cr6,r10,5
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 5, so);
  // ble cr6,0x821306c4
  if (!cr6.gt) goto loc_821306C4;
  // stw r25,0(r11)
  guest::StoreU32(schema::ScreenObject(uint32_t(r11) - 127984).end_word_address(), uint32_t(r25));
  // li r10,0
  r10 = uint64_t(int64_t(0));
  // b 0x821306d8
  goto loc_821306D8;
loc_821306C4:
  // cmpwi cr6,r10,-5
  cr6 = lifted::Compare<int32_t>(int32_t(r10), -5, so);
  // bge cr6,0x821306dc
  if (!cr6.lt) goto loc_821306DC;
  // li r10,-5
  r10 = uint64_t(int64_t(-5));
  // stw r10,0(r11)
  guest::StoreU32(schema::ScreenObject(uint32_t(r11) - 127984).end_word_address(), uint32_t(r10));
  // li r10,1
  r10 = uint64_t(int64_t(1));
loc_821306D8:
  // stb r10,0(r9)
  guest::StoreU8(schema::ScreenObject(uint32_t(r9) - 127988).end_flag_address(), uint8_t(r10));
loc_821306DC:
  // lwz r30,0(r11)
  r30 = guest::LoadU32(schema::ScreenObject(uint32_t(r11) - 127984).end_word_address());
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lbz r28,0(r9)
  r28 = guest::LoadU8(schema::ScreenObject(uint32_t(r9) - 127988).end_flag_address());
  // lis r8,-32256
  r8 = uint64_t(int64_t(-2113929216));
  // lis r9,-32256
  r9 = uint64_t(int64_t(-2113929216));
  // lis r10,-32256
  r10 = uint64_t(int64_t(-2113929216));
  // li r29,0
  r29 = uint64_t(int64_t(0));
  // lfs f30,7140(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 7140);
  f30 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f20,10712(r8)
  temp.u32 = guest::LoadU32(uint32_t(r8) + 10712);
  f20 = double(temp.f32);
  // fmuls f23,f19,f30
  f23 = double(float(f19 * f30));
  // lfs f21,9576(r9)
  temp.u32 = guest::LoadU32(uint32_t(r9) + 9576);
  f21 = double(temp.f32);
  // lfs f28,10568(r10)
  temp.u32 = guest::LoadU32(uint32_t(r10) + 10568);
  f28 = double(temp.f32);
  // lfs f24,-30704(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -30704);
  f24 = double(temp.f32);
loc_82130714:
  // addi r27,r29,1
  r27 = uint64_t(int64_t(int64_t(r29) + 1));
  // li r31,0
  r31 = uint64_t(int64_t(0));
  // clrldi r11,r27,32
  r11 = r27 & 0xFFFFFFFF;
  // std r11,88(r1)
  guest::StoreU64(uint32_t(r1) + 88, r11);
  // lfd f0,88(r1)
  lifted::ScalarFloatMode();
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 88)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // frsp f25,f0
  f25 = double(float(f0));
  // fmuls f22,f25,f24
  f22 = double(float(f25 * f24));
loc_82130734:
  // clrldi r11,r31,32
  r11 = r31 & 0xFFFFFFFF;
  // std r11,80(r1)
  guest::StoreU64(uint32_t(r1) + 80, r11);
  // lfd f0,80(r1)
  lifted::ScalarFloatMode();
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 80)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // frsp f0,f0
  f0 = double(float(f0));
  // fmuls f31,f0,f28
  f31 = double(float(f0 * f28));
  // fmr f1,f31
  f1 = f31;
  // bl 0x825a8978
  // (left out: dead in C++)
  { const lifted::Result o = game::cos(LIFTED_ARGS(0x82130754, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,8(r26)
  r11 = guest::LoadU32(schema::ScreenObject(uint32_t(r26)).width_address());
  // fmr f0,f1
  lifted::ScalarFloatMode();
  f0 = f1;
  // fmr f1,f31
  f1 = f31;
  // std r11,96(r1)
  guest::StoreU64(uint32_t(r1) + 96, r11);
  // frsp f0,f0
  f0 = double(float(f0));
  // fmadds f0,f0,f22,f30
  f0 = ((base::Fmadds(f0, f22, f30)));
  // lfd f13,96(r1)
  f13 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 96)));
  // fcfid f13,f13
  f13 = double(std::bit_cast<int64_t>(f13));
  // frsp f13,f13
  f13 = double(float(f13));
  // fmuls f27,f0,f13
  f27 = double(float(f0 * f13));
  // bl 0x825a88a0
  // (left out: dead in C++)
  { const lifted::Result o = game::sin(LIFTED_ARGS(0x82130780, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,12(r26)
  r11 = guest::LoadU32(schema::ScreenObject(uint32_t(r26)).height_address());
  // frsp f13,f1
  lifted::ScalarFloatMode();
  f13 = double(float(f1));
  // lfs f0,0(r24)
  temp.u32 = guest::LoadU32(schema::ScreenObject(uint32_t(r24) - 127980).end_0_address());
  f0 = double(temp.f32);
  // fcmpu cr6,f0,f23
  cr6 = lifted::CompareFloat(f0, f23);
  // std r11,104(r1)
  guest::StoreU64(uint32_t(r1) + 104, r11);
  // fmadds f13,f13,f22,f30
  f13 = ((base::Fmadds(f13, f22, f30)));
  // lfd f12,104(r1)
  f12 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 104)));
  // fcfid f12,f12
  f12 = double(std::bit_cast<int64_t>(f12));
  // frsp f12,f12
  f12 = double(float(f12));
  // fmuls f26,f13,f12
  f26 = double(float(f13 * f12));
  // bge cr6,0x821307d0
  if (!cr6.lt) goto loc_821307D0;
  // clrldi r11,r29,32
  r11 = r29 & 0xFFFFFFFF;
  // fdivs f13,f0,f23
  f13 = double(float(f0 / f23));
  // std r11,112(r1)
  guest::StoreU64(uint32_t(r1) + 112, r11);
  // fmuls f13,f13,f21
  f13 = double(float(f13 * f21));
  // lfd f12,112(r1)
  f12 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 112)));
  // fcfid f12,f12
  f12 = double(std::bit_cast<int64_t>(f12));
  // frsp f12,f12
  f12 = double(float(f12));
  // fcmpu cr6,f12,f13
  cr6 = lifted::CompareFloat(f12, f13);
  // ble cr6,0x82130800
  if (!cr6.gt) goto loc_82130800;
loc_821307D0:
  // fcmpu cr6,f0,f23
  lifted::ScalarFloatMode();
  cr6 = lifted::CompareFloat(f0, f23);
  // blt cr6,0x82130830
  if (cr6.lt) goto loc_82130830;
  // clrldi r11,r29,32
  r11 = r29 & 0xFFFFFFFF;
  // fsubs f0,f0,f23
  f0 = double(float(f0 - f23));
  // std r11,120(r1)
  guest::StoreU64(uint32_t(r1) + 120, r11);
  // fdivs f0,f0,f23
  f0 = double(float(f0 / f23));
  // fmuls f0,f0,f21
  f0 = double(float(f0 * f21));
  // lfd f13,120(r1)
  f13 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 120)));
  // fcfid f13,f13
  f13 = double(std::bit_cast<int64_t>(f13));
  // frsp f13,f13
  f13 = double(float(f13));
  // fcmpu cr6,f13,f0
  cr6 = lifted::CompareFloat(f13, f0);
  // blt cr6,0x82130830
  if (cr6.lt) goto loc_82130830;
loc_82130800:
  // divw r10,r30,r25
  r10 = uint32_t((int32_t(r25) && !(int32_t(r30) == INT32_MIN && int32_t(r25) == -1)) ? int32_t(r30) / int32_t(r25) : 0);
  // add r11,r31,r30
  r11 = r31 + r30;
  // extsw r10,r10
  r10 = uint64_t(int64_t(int32_t(r10)));
  // extsw r11,r11
  r11 = uint64_t(int64_t(int32_t(r11)));
  // std r10,136(r1)
  guest::StoreU64(uint32_t(r1) + 136, r10);
  // std r11,128(r1)
  guest::StoreU64(uint32_t(r1) + 128, r11);
  // lfd f13,136(r1)
  lifted::ScalarFloatMode();
  f13 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 136)));
  // fcfid f13,f13
  f13 = double(std::bit_cast<int64_t>(f13));
  // lfd f0,128(r1)
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 128)));
  // frsp f13,f13
  f13 = double(float(f13));
  // fmuls f29,f13,f20
  f29 = double(float(f13 * f20));
  // b 0x82130840
  goto loc_82130840;
loc_82130830:
  // extsw r11,r31
  r11 = uint64_t(int64_t(int32_t(r31)));
  // fmr f29,f18
  lifted::ScalarFloatMode();
  f29 = f18;
  // std r11,144(r1)
  guest::StoreU64(uint32_t(r1) + 144, r11);
  // lfd f0,144(r1)
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 144)));
loc_82130840:
  // fcfid f0,f0
  lifted::ScalarFloatMode();
  f0 = double(std::bit_cast<int64_t>(f0));
  // frsp f0,f0
  f0 = double(float(f0));
  // fmuls f31,f0,f28
  f31 = double(float(f0 * f28));
  // fmr f1,f31
  f1 = f31;
  // bl 0x825a8978
  // (left out: dead in C++)
  { const lifted::Result o = game::cos(LIFTED_ARGS(0x82130854, r31)); r3 = o.r3; f1 = o.f1; }
  // fmr f0,f1
  lifted::ScalarFloatMode();
  f0 = f1;
  // fmr f1,f31
  f1 = f31;
  // frsp f31,f0
  f31 = double(float(f0));
  // bl 0x825a88a0
  // (left out: dead in C++)
  { const lifted::Result o = game::sin(LIFTED_ARGS(0x82130864, r31)); r3 = o.r3; f1 = o.f1; }
  // fadds f0,f29,f24
  lifted::ScalarFloatMode();
  f0 = double(float(f29 + f24));
  // mr r3,r26
  r3 = r26;
  // fmr f13,f1
  f13 = f1;
  // fmr f2,f26
  f2 = f26;
  // fmr f1,f27
  f1 = f27;
  // fmuls f12,f0,f25
  f12 = double(float(f0 * f25));
  // frsp f13,f13
  f13 = double(float(f13));
  // fmuls f0,f0,f25
  f0 = double(float(f0 * f25));
  // fmadds f4,f12,f13,f30
  f4 = ((base::Fmadds(f12, f13, f30)));
  // fmadds f3,f0,f31,f30
  f3 = ((base::Fmadds(f0, f31, f30)));
  // bl 0x82130330
  // (left out: dead in C++)
  { const lifted::Result o = lifted::f82130330(r1, r13, r3, f1, f2, f3, f4); r3 = o.r3; f1 = o.f1; }
  // addi r31,r31,10
  r31 = uint64_t(int64_t(int64_t(r31) + 10));
  // cmplwi cr6,r31,360
  cr6 = lifted::Compare<uint32_t>(uint32_t(r31), 360, so);
  // blt cr6,0x82130734
  if (cr6.lt) goto loc_82130734;
  // clrlwi. r11,r28,24
  r11 = uint32_t(r28) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq 0x821308ac
  if (cr0.eq) goto loc_821308AC;
  // addi r30,r30,2
  r30 = uint64_t(int64_t(int64_t(r30) + 2));
  // b 0x821308b0
  goto loc_821308B0;
loc_821308AC:
  // addi r30,r30,-2
  r30 = uint64_t(int64_t(int64_t(r30) + -2));
loc_821308B0:
  // cmpwi cr6,r30,5
  cr6 = lifted::Compare<int32_t>(int32_t(r30), 5, so);
  // ble cr6,0x821308c4
  if (!cr6.gt) goto loc_821308C4;
  // mr r30,r25
  r30 = r25;
  // li r28,0
  r28 = uint64_t(int64_t(0));
  // b 0x821308d4
  goto loc_821308D4;
loc_821308C4:
  // cmpwi cr6,r30,-5
  cr6 = lifted::Compare<int32_t>(int32_t(r30), -5, so);
  // bge cr6,0x821308d4
  if (!cr6.lt) goto loc_821308D4;
  // li r30,-5
  r30 = uint64_t(int64_t(-5));
  // li r28,1
  r28 = uint64_t(int64_t(1));
loc_821308D4:
  // mr r29,r27
  r29 = r27;
  // cmplwi cr6,r29,20
  cr6 = lifted::Compare<uint32_t>(uint32_t(r29), 20, so);
  // blt cr6,0x82130714
  if (cr6.lt) goto loc_82130714;
  // addis r29,r26,2
  r29 = uint64_t(int64_t(int64_t(r26) + 131072));
  // li r30,0
  r30 = uint64_t(int64_t(0));
  // addi r29,r29,-3096
  r29 = uint64_t(int64_t(int64_t(r29) + -3096));
  // lwz r11,0(r29)
  r11 = guest::LoadU32(schema::ScreenObject(uint32_t(r29) - 127976).ring_vertex_count_address());
  // cmplwi cr6,r11,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  // ble cr6,0x82130944
  if (!cr6.gt) goto loc_82130944;
  // addis r31,r26,1
  r31 = uint64_t(int64_t(int64_t(r26) + 65536));
  // addi r31,r31,10604
  r31 = uint64_t(int64_t(int64_t(r31) + 10604));
loc_82130900:
  // addi r7,r1,88
  r7 = uint64_t(int64_t(int64_t(r1) + 88));
  // lfs f1,-4(r31)
  lifted::ScalarFloatMode();
  temp.u32 = LoadRingWord(uint32_t(r31) - 4);
  f1 = double(temp.f32);
  // addi r6,r1,80
  r6 = uint64_t(int64_t(int64_t(r1) + 80));
  // lfs f2,0(r31)
  temp.u32 = LoadRingWord(uint32_t(r31));
  f2 = double(temp.f32);
  // mr r3,r26
  r3 = r26;
  // bl 0x82130490
  // (left out: dead in C++)
  { const lifted::Result o = lifted::f82130490(r1, r13, r3, r6, r7, f1, f2); r3 = o.r3; f1 = o.f1; }
  // clrlwi. r11,r3,24
  r11 = uint32_t(r3) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq 0x82130930
  if (cr0.eq) goto loc_82130930;
  // lfs f0,80(r1)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r1) + 80);
  f0 = double(temp.f32);
  // lfs f13,88(r1)
  temp.u32 = guest::LoadU32(uint32_t(r1) + 88);
  f13 = double(temp.f32);
  // stfs f0,8(r31)
  temp.f32 = float(f0);
  StoreRingWord(uint32_t(r31) + 8, temp.u32);
  // stfs f13,12(r31)
  temp.f32 = float(f13);
  StoreRingWord(uint32_t(r31) + 12, temp.u32);
loc_82130930:
  // lwz r11,0(r29)
  r11 = guest::LoadU32(schema::ScreenObject(uint32_t(r29) - 127976).ring_vertex_count_address());
  // addi r30,r30,1
  r30 = uint64_t(int64_t(int64_t(r30) + 1));
  // addi r31,r31,20
  r31 = uint64_t(int64_t(int64_t(r31) + 20));
  // cmplw cr6,r30,r11
  cr6 = lifted::Compare<uint32_t>(uint32_t(r30), uint32_t(r11), so);
  // blt cr6,0x82130900
  if (cr6.lt) goto loc_82130900;
loc_82130944:
  // lis r11,1
  r11 = uint64_t(int64_t(65536));
  // lfs f0,0(r24)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(schema::ScreenObject(uint32_t(r24) - 127980).end_0_address());
  f0 = double(temp.f32);
  // fdivs f13,f0,f19
  f13 = double(float(f0 / f19));
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // ori r11,r11,62460
  r11 = r11 | 62460;
  // fcmpu cr6,f0,f18
  cr6 = lifted::CompareFloat(f0, f18);
  // stfsx f13,r26,r11
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r26) + uint32_t(r11), temp.u32);
  // bne cr6,0x82130968
  if (!cr6.eq) goto loc_82130968;
  // li r3,0
  r3 = uint64_t(int64_t(0));
loc_82130968:
  // addi r1,r1,336
  r1 = uint64_t(int64_t(int64_t(r1) + 336));
  // addi r12,r1,-72
  r12 = uint64_t(int64_t(int64_t(r1) + -72));
  // bl 0x825a793c
  // (left out: dead in C++)
  // (left out: dead in C++)
  // b 0x825a6ec8
  // (left out: dead in C++)
  return {r3, f1};
}

}  // namespace screen_objects

ITC_NATIVE_ENTRY_ALWAYS(8212F148) {
  const lifted::Args a = ctx.ToArgs();
  ctx.Apply(screen_objects::BuildFan(a.r1, a.r13, a.r[0], a.f[0]));
}

ITC_NATIVE_ENTRY_ALWAYS(8212F538) {
  const lifted::Args a = ctx.ToArgs();
  ctx.Apply(screen_objects::UpdateFanCoordinates(a.r1, a.r13, a.r[0], a.r[1], a.r[2], a.r[3],
                                                 a.r[4], a.r[5], a.f[0]));
}

ITC_NATIVE_ENTRY_ALWAYS(82130618) {
  const lifted::Args a = ctx.ToArgs();
  ctx.Apply(screen_objects::UpdateRingCoordinates(a.r1, a.r13, a.r[0]));
}
