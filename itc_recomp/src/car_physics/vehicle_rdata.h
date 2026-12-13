// The image's .rdata floats the vehicle's updates read (vehicle_update.cpp,
// vehicle_state.cpp; the host-order plan's wave A2), as host values: the
// bits of the word at each address, read without a load from the image (an
// lfs of the word gives rdata::Float's double, an lfs then stfs stores
// rdata::Bits). Only .rdata (0x82000600 to 0x82077400), which nothing
// writes (read-only on the 360); an address not listed here doesn't compile.
// The values are default.xex's (src/image/image_rdata.cpp).

#pragma once

#include "car_physics/float_ops.h"

#include <bit>
#include <cstdint>

namespace car_physics::rdata {

struct Word {
  uint32_t address;
  uint32_t bits;
};

inline constexpr Word kWords[] = {
    {0x82000A30, 0x3F800000U},  // 1.0 (ops::kOne)
    {0x82000A34, 0x00000000U},  // 0.0 (ops::kZero)
    {0x82000D44, 0x41F00000U},  // 30.0
    {0x82001070, 0x3F4CCCCDU},  // 0.800000011920929
    {0x82001BE0, 0xBF800000U},  // -1.0
    {0x82001BE4, 0x3F000000U},  // 0.5
    {0x82001FB4, 0x3FC90FDBU},  // 1.5707963705062866
    {0x82001FBC, 0x3DCCCCCDU},  // 0.10000000149011612
    {0x82001FD4, 0x44FA0000U},  // 2000.0
    {0x820021E4, 0x40400000U},  // 3.0
    {0x820021E8, 0x40000000U},  // 2.0
    {0x820021F4, 0x40A00000U},  // 5.0
    {0x820021F8, 0x40800000U},  // 4.0
    {0x82002204, 0x3D4CCCCDU},  // 0.05000000074505806
    {0x82002208, 0x3E4CCCCDU},  // 0.20000000298023224
    {0x8200222C, 0x3C23D70AU},  // 0.009999999776482582
    {0x82002568, 0x41A00000U},  // 20.0
    {0x820027A8, 0x3FC00000U},  // 1.5
    {0x82002808, 0x3F22F983U},  // 0.6366197466850281
    {0x82002958, 0x3E2AAAABU},  // 0.1666666716337204
    {0x82002968, 0x3E800000U},  // 0.25
    {0x8200296C, 0x3E99999AU},  // 0.30000001192092896
    {0x82002978, 0x42700000U},  // 60.0
    {0x8200297C, 0x43020000U},  // 130.0
    {0x82002980, 0x411CCCCDU},  // 9.800000190734863
    {0x8200299C, 0x3EA00000U},  // 0.3125
    {0x820029A0, 0x3E200000U},  // 0.15625
    {0x820029A4, 0x4118C9EBU},  // 9.549296379089355
    {0x820029A8, 0x3DD67750U},  // 0.10471975803375244
    {0x820029D0, 0x41700000U},  // 15.0
    {0x820029D4, 0x3F99999AU},  // 1.2000000476837158
    {0x820029D8, 0x3A83126FU},  // 0.0010000000474974513
    {0x820029DC, 0x3F866666U},  // 1.0499999523162842
    {0x820029E4, 0x3ADA740EU},  // 0.0016666667070239782
    {0x820029E8, 0x3C888889U},  // 0.01666666753590107
    {0x820029EC, 0x3D088889U},  // 0.03333333507180214
    {0x820029F0, 0x3FA66666U},  // 1.2999999523162842
    {0x820029F4, 0x35EF08EBU},  // 1.7809483097153134e-06
    {0x820029F8, 0xBDCCCCCDU},  // -0.10000000149011612
    {0x820029FC, 0x366F08EBU},  // 3.5618966194306267e-06
    {0x82002A00, 0xBE99999AU},  // -0.30000001192092896
    {0x82002A04, 0x3F266666U},  // 0.6499999761581421
    {0x82002A08, 0x3BA3D70AU},  // 0.004999999888241291
    {0x82002A0C, 0x42C80000U},  // 100.0
    {0x82002A10, 0x3ECCCCCDU},  // 0.4000000059604645
    {0x82002A14, 0x3F19999AU},  // 0.6000000238418579
    {0x82002A1C, 0x3DA3D70AU},  // 0.07999999821186066
    {0x82002A20, 0x428C0000U},  // 70.0
    {0x82002A24, 0xC1400000U},  // -12.0
    {0x82002A28, 0x437A0000U},  // 250.0
    {0x82002A2C, 0x3F666666U},  // 0.8999999761581421
    {0x82002A30, 0x3F7D70A4U},  // 0.9900000095367432
    {0x82002A34, 0x3F733333U},  // 0.949999988079071
    {0x82002A38, 0x3EAAAAABU},  // 0.3333333432674408
    {0x82002A3C, 0x3F333333U},  // 0.699999988079071
    {0x82002A40, 0x3FA00000U},  // 1.25
    {0x82002A44, 0x3727C5ACU},  // 9.999999747378752e-06
    {0x82002A48, 0x3BCA4588U},  // 0.006172839552164078
    {0x82002A4C, 0x3D638E39U},  // 0.0555555559694767
    {0x82002A50, 0xBFC90FDBU},  // -1.5707963705062866
    {0x82002A54, 0x3A1D4952U},  // 0.0006000000284984708
    {0x82002A60, 0x3D000000U},  // 0.03125
    {0x82002A64, 0x3ECCCCCCU},  // 0.3999999761581421
    {0x82002A68, 0x3CE38E3AU},  // 0.0277777798473835
    {0x82002A6C, 0x3DAB92A7U},  // 0.08377581089735031
    {0x82002A70, 0x42213333U},  // 40.29999923706055
    {0x82002A74, 0x3F8071C3U},  // 1.0034717321395874
    {0x82002A78, 0x3F7F1D44U},  // 0.9965403079986572
    {0x82002A7C, 0x3E567750U},  // 0.20943951606750488
    {0x82002A80, 0x3DB870D9U},  // 0.09005898982286453
    {0x82002A84, 0x451C4000U},  // 2500.0
};

// The word at `address`, which must be listed above.
consteval uint32_t Bits(uint32_t address) {
  for (const Word& word : kWords) {
    if (word.address == address) {
      return word.bits;
    }
  }
  throw "car_physics::rdata: an address not listed in kWords";
}

// The float at `address` as lfs gives it.
consteval double Float(uint32_t address) {
  return ops::RdataFloat(Bits(address));
}

// The double at 0x82002A58 (its words 0x3FC99999 and 0x9999999A): 0.2.
inline constexpr double k82002A58 = std::bit_cast<double>(0x3FC999999999999AULL);

}  // namespace car_physics::rdata
