// The views of docs/functions/vehicle.md's types (docs/archived_docs/e5-native.md, step 2):
// written by itc_recomp/tools/schema_gen.py from itc_recomp/schema/vehicle.toml.
// Don't edit it by hand: edit the schema and run the tool again.

#pragma once

#include "schema/types.h"

namespace schema {

// embedded; measure: Vehicle@+6160
#pragma pack(push, 1)
struct VehicleStatusData {
  float speed_kmh = 0;  // +0
  uint16_t route_section = 0;  // +4
  uint16_t route_slice = 0;  // +6
  uint32_t wrong_way = 0;  // +8
  uint32_t unknown_12 = 0;  // +12
  float heading_x = 0;  // +16
  float heading_y = 0;  // +20
  float heading_z = 0;  // +24
  float heading_w = 0;  // +28
  float direction_x = 0;  // +32
  float direction_y = 0;  // +36
  float direction_z = 0;  // +40
  float direction_w = 0;  // +44
  float slice_point_x = 0;  // +48
  float slice_point_y = 0;  // +52
  float slice_point_z = 0;  // +56
  float slice_point_w = 0;  // +60
  float across = 0;  // +64
  float along = 0;  // +68
  uint32_t landing_ticks = 0;  // +72
  float unknown_76 = 0;  // +76
  uint32_t unknown_80 = 0;  // +80
  float trip_km = 0;  // +84
  float total_km = 0;  // +88
  float water_temperature = 0;  // +92
  float oil_temperature = 0;  // +96
  float engine_output = 0;  // +100
  float torque_scale = 0;  // +104
};
#pragma pack(pop)
static_assert(sizeof(VehicleStatusData) == 108);
inline constexpr memory::LayoutField kVehicleStatusFields[] = {{0, 4}, {4, 2}, {6, 2}, {8, 4}, {12, 4}, {16, 4}, {20, 4}, {24, 4}, {28, 4}, {32, 4}, {36, 4}, {40, 4}, {44, 4}, {48, 4}, {52, 4}, {56, 4}, {60, 4}, {64, 4}, {68, 4}, {72, 4}, {76, 4}, {80, 4}, {84, 4}, {88, 4}, {92, 4}, {96, 4}, {100, 4}, {104, 4}};
inline constexpr memory::Layout kVehicleStatusLayout = {kVehicleStatusFields, 28};

struct VehicleStatus : View {
  using View::View;
  static constexpr uint32_t kSize = 108;
  static constexpr bool kHost = true;
  static constexpr bool kDual = false;
  VehicleStatusData* data() const { return static_cast<VehicleStatusData*>(memory::HandleObject(address)); }
  static VehicleStatus New() {
    return VehicleStatus(memory::MakeHandle(new VehicleStatusData(), sizeof(VehicleStatusData), "VehicleStatus", &kVehicleStatusLayout));
  }
  template <uint32_t Stride = kSize>
  static VehicleStatus NewArray(uint32_t count) {
    static_assert(sizeof(VehicleStatusData) == Stride, "an array's stride is the guest size");
    auto* p = static_cast<VehicleStatusData*>(::operator new(sizeof(VehicleStatusData) * std::max<uint32_t>(count, 1)));
    for (uint32_t i = 0; i < count; i++) new (p + i) VehicleStatusData();
    return VehicleStatus(memory::MakeHandle(p, sizeof(VehicleStatusData) * count, "VehicleStatus", &kVehicleStatusLayout, sizeof(VehicleStatusData)));
  }
  VehicleStatus at(uint32_t i) const { return VehicleStatus(address + i * kSize); }
  void Delete() const { if (address) memory::FreeHandle(address); }
  VehicleStatusData* direct() const { return static_cast<VehicleStatusData*>(memory::HandleOwn(address, &kVehicleStatusLayout)); }
  uint64_t load_at(uint32_t offset, uint32_t width) const { if (auto* d = direct()) return memory::LoadOverlay(reinterpret_cast<const uint8_t*>(d), kVehicleStatusLayout, offset, width); return memory::IsHandle(address + offset) ? memory::OwnerLoad(address + offset, width) : width == 1 ? guest::LoadU8(address + offset) : width == 2 ? guest::LoadU16(address + offset) : width == 4 ? guest::LoadU32(address + offset) : guest::LoadU64(address + offset); }
  void store_at(uint32_t offset, uint32_t width, uint64_t v) const { if (auto* d = direct()) { memory::StoreOverlay(reinterpret_cast<uint8_t*>(d), kVehicleStatusLayout, offset, width, v); return; } if (memory::IsHandle(address + offset)) memory::OwnerStore(address + offset, width, v); else if (width == 1) guest::StoreU8(address + offset, uint8_t(v)); else if (width == 2) guest::StoreU16(address + offset, uint16_t(v)); else if (width == 4) guest::StoreU32(address + offset, uint32_t(v)); else guest::StoreU64(address + offset, v); }
  // the speed in km/h (Vehicle::Tick: the vehicle's +48 x 3.6)
  uint32_t speed_kmh_address() const { return address + 0; }
  uint32_t speed_kmh_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->speed_kmh); return uint32_t((memory::IsHandle(address + 0) ? uint32_t(memory::OwnerLoad(address + 0, 4)) : guest::LoadU32(address + 0))); }
  void set_speed_kmh_bits(uint32_t v) const { if (auto* d = direct()) { d->speed_kmh = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 0)) memory::OwnerStore(address + 0, 4, v); else guest::StoreU32(address + 0, v); }
  float speed_kmh() const { return std::bit_cast<float>(speed_kmh_bits()); }
  void set_speed_kmh(float v) const { set_speed_kmh_bits(std::bit_cast<uint32_t>(v)); }
  // the car's route position (the vehicle's +5236); -1 at the reset
  uint32_t route_section_address() const { return address + 4; }
  uint16_t route_section_bits() const { if (auto* d = direct()) return d->route_section; return uint16_t((memory::IsHandle(address + 4) ? uint16_t(memory::OwnerLoad(address + 4, 2)) : guest::LoadU16(address + 4))); }
  void set_route_section_bits(uint16_t v) const { if (auto* d = direct()) { d->route_section = v; return; } if (memory::IsHandle(address + 4)) memory::OwnerStore(address + 4, 2, v); else guest::StoreU16(address + 4, v); }
  uint16_t route_section() const { if (auto* d = direct()) return d->route_section; return uint16_t((memory::IsHandle(address + 4) ? uint16_t(memory::OwnerLoad(address + 4, 2)) : guest::LoadU16(address + 4))); }
  void set_route_section(uint16_t v) const { if (auto* d = direct()) { d->route_section = v; return; } if (memory::IsHandle(address + 4)) memory::OwnerStore(address + 4, 2, v); else guest::StoreU16(address + 4, v); }
  // (the vehicle's +5238); -1 at the reset
  uint32_t route_slice_address() const { return address + 6; }
  uint16_t route_slice_bits() const { if (auto* d = direct()) return d->route_slice; return uint16_t((memory::IsHandle(address + 6) ? uint16_t(memory::OwnerLoad(address + 6, 2)) : guest::LoadU16(address + 6))); }
  void set_route_slice_bits(uint16_t v) const { if (auto* d = direct()) { d->route_slice = v; return; } if (memory::IsHandle(address + 6)) memory::OwnerStore(address + 6, 2, v); else guest::StoreU16(address + 6, v); }
  uint16_t route_slice() const { if (auto* d = direct()) return d->route_slice; return uint16_t((memory::IsHandle(address + 6) ? uint16_t(memory::OwnerLoad(address + 6, 2)) : guest::LoadU16(address + 6))); }
  void set_route_slice(uint16_t v) const { if (auto* d = direct()) { d->route_slice = v; return; } if (memory::IsHandle(address + 6)) memory::OwnerStore(address + 6, 2, v); else guest::StoreU16(address + 6, v); }
  // probably wrong way: set past 135 degrees off the slice's direction, cleared under 120
  uint32_t wrong_way_address() const { return address + 8; }
  uint32_t wrong_way_bits() const { if (auto* d = direct()) return d->wrong_way; return uint32_t((memory::IsHandle(address + 8) ? uint32_t(memory::OwnerLoad(address + 8, 4)) : guest::LoadU32(address + 8))); }
  void set_wrong_way_bits(uint32_t v) const { if (auto* d = direct()) { d->wrong_way = v; return; } if (memory::IsHandle(address + 8)) memory::OwnerStore(address + 8, 4, v); else guest::StoreU32(address + 8, v); }
  uint32_t wrong_way() const { if (auto* d = direct()) return d->wrong_way; return uint32_t((memory::IsHandle(address + 8) ? uint32_t(memory::OwnerLoad(address + 8, 4)) : guest::LoadU32(address + 8))); }
  void set_wrong_way(uint32_t v) const { if (auto* d = direct()) { d->wrong_way = v; return; } if (memory::IsHandle(address + 8)) memory::OwnerStore(address + 8, 4, v); else guest::StoreU32(address + 8, v); }
  // 0 at the reset
  uint32_t unknown_12_address() const { return address + 12; }
  uint32_t unknown_12_bits() const { if (auto* d = direct()) return d->unknown_12; return uint32_t((memory::IsHandle(address + 12) ? uint32_t(memory::OwnerLoad(address + 12, 4)) : guest::LoadU32(address + 12))); }
  void set_unknown_12_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_12 = v; return; } if (memory::IsHandle(address + 12)) memory::OwnerStore(address + 12, 4, v); else guest::StoreU32(address + 12, v); }
  uint32_t unknown_12() const { if (auto* d = direct()) return d->unknown_12; return uint32_t((memory::IsHandle(address + 12) ? uint32_t(memory::OwnerLoad(address + 12, 4)) : guest::LoadU32(address + 12))); }
  void set_unknown_12(uint32_t v) const { if (auto* d = direct()) { d->unknown_12 = v; return; } if (memory::IsHandle(address + 12)) memory::OwnerStore(address + 12, 4, v); else guest::StoreU32(address + 12, v); }
  // the body's x axis, flat (y 0.0), normalized
  uint32_t heading_address() const { return address + 16; }
  uint8_t* heading() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 16 : guest::Pointer(address + 16); }
  uint32_t heading_x_address() const { return address + 16; }
  uint32_t heading_x_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->heading_x); return uint32_t((memory::IsHandle(address + 16) ? uint32_t(memory::OwnerLoad(address + 16, 4)) : guest::LoadU32(address + 16))); }
  void set_heading_x_bits(uint32_t v) const { if (auto* d = direct()) { d->heading_x = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 16)) memory::OwnerStore(address + 16, 4, v); else guest::StoreU32(address + 16, v); }
  float heading_x() const { return std::bit_cast<float>(heading_x_bits()); }
  void set_heading_x(float v) const { set_heading_x_bits(std::bit_cast<uint32_t>(v)); }
  // the heading's y, set to 0.0
  uint32_t heading_y_address() const { return address + 20; }
  uint32_t heading_y_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->heading_y); return uint32_t((memory::IsHandle(address + 20) ? uint32_t(memory::OwnerLoad(address + 20, 4)) : guest::LoadU32(address + 20))); }
  void set_heading_y_bits(uint32_t v) const { if (auto* d = direct()) { d->heading_y = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 20)) memory::OwnerStore(address + 20, 4, v); else guest::StoreU32(address + 20, v); }
  float heading_y() const { return std::bit_cast<float>(heading_y_bits()); }
  void set_heading_y(float v) const { set_heading_y_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t heading_z_address() const { return address + 24; }
  uint32_t heading_z_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->heading_z); return uint32_t((memory::IsHandle(address + 24) ? uint32_t(memory::OwnerLoad(address + 24, 4)) : guest::LoadU32(address + 24))); }
  void set_heading_z_bits(uint32_t v) const { if (auto* d = direct()) { d->heading_z = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 24)) memory::OwnerStore(address + 24, 4, v); else guest::StoreU32(address + 24, v); }
  float heading_z() const { return std::bit_cast<float>(heading_z_bits()); }
  void set_heading_z(float v) const { set_heading_z_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t heading_w_address() const { return address + 28; }
  uint32_t heading_w_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->heading_w); return uint32_t((memory::IsHandle(address + 28) ? uint32_t(memory::OwnerLoad(address + 28, 4)) : guest::LoadU32(address + 28))); }
  void set_heading_w_bits(uint32_t v) const { if (auto* d = direct()) { d->heading_w = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 28)) memory::OwnerStore(address + 28, 4, v); else guest::StoreU32(address + 28, v); }
  float heading_w() const { return std::bit_cast<float>(heading_w_bits()); }
  void set_heading_w(float v) const { set_heading_w_bits(std::bit_cast<uint32_t>(v)); }
  // the slice's direction, normalized
  uint32_t direction_address() const { return address + 32; }
  uint8_t* direction() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 32 : guest::Pointer(address + 32); }
  uint32_t direction_x_address() const { return address + 32; }
  uint32_t direction_x_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->direction_x); return uint32_t((memory::IsHandle(address + 32) ? uint32_t(memory::OwnerLoad(address + 32, 4)) : guest::LoadU32(address + 32))); }
  void set_direction_x_bits(uint32_t v) const { if (auto* d = direct()) { d->direction_x = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 32)) memory::OwnerStore(address + 32, 4, v); else guest::StoreU32(address + 32, v); }
  float direction_x() const { return std::bit_cast<float>(direction_x_bits()); }
  void set_direction_x(float v) const { set_direction_x_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t direction_y_address() const { return address + 36; }
  uint32_t direction_y_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->direction_y); return uint32_t((memory::IsHandle(address + 36) ? uint32_t(memory::OwnerLoad(address + 36, 4)) : guest::LoadU32(address + 36))); }
  void set_direction_y_bits(uint32_t v) const { if (auto* d = direct()) { d->direction_y = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 36)) memory::OwnerStore(address + 36, 4, v); else guest::StoreU32(address + 36, v); }
  float direction_y() const { return std::bit_cast<float>(direction_y_bits()); }
  void set_direction_y(float v) const { set_direction_y_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t direction_z_address() const { return address + 40; }
  uint32_t direction_z_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->direction_z); return uint32_t((memory::IsHandle(address + 40) ? uint32_t(memory::OwnerLoad(address + 40, 4)) : guest::LoadU32(address + 40))); }
  void set_direction_z_bits(uint32_t v) const { if (auto* d = direct()) { d->direction_z = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 40)) memory::OwnerStore(address + 40, 4, v); else guest::StoreU32(address + 40, v); }
  float direction_z() const { return std::bit_cast<float>(direction_z_bits()); }
  void set_direction_z(float v) const { set_direction_z_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t direction_w_address() const { return address + 44; }
  uint32_t direction_w_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->direction_w); return uint32_t((memory::IsHandle(address + 44) ? uint32_t(memory::OwnerLoad(address + 44, 4)) : guest::LoadU32(address + 44))); }
  void set_direction_w_bits(uint32_t v) const { if (auto* d = direct()) { d->direction_w = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 44)) memory::OwnerStore(address + 44, 4, v); else guest::StoreU32(address + 44, v); }
  float direction_w() const { return std::bit_cast<float>(direction_w_bits()); }
  void set_direction_w(float v) const { set_direction_w_bits(std::bit_cast<uint32_t>(v)); }
  // the car's point on the slice
  uint32_t slice_point_address() const { return address + 48; }
  uint8_t* slice_point() const { return memory::IsHandle(address) ? static_cast<uint8_t*>(memory::HandleObject(address)) + 48 : guest::Pointer(address + 48); }
  uint32_t slice_point_x_address() const { return address + 48; }
  uint32_t slice_point_x_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->slice_point_x); return uint32_t((memory::IsHandle(address + 48) ? uint32_t(memory::OwnerLoad(address + 48, 4)) : guest::LoadU32(address + 48))); }
  void set_slice_point_x_bits(uint32_t v) const { if (auto* d = direct()) { d->slice_point_x = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 48)) memory::OwnerStore(address + 48, 4, v); else guest::StoreU32(address + 48, v); }
  float slice_point_x() const { return std::bit_cast<float>(slice_point_x_bits()); }
  void set_slice_point_x(float v) const { set_slice_point_x_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t slice_point_y_address() const { return address + 52; }
  uint32_t slice_point_y_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->slice_point_y); return uint32_t((memory::IsHandle(address + 52) ? uint32_t(memory::OwnerLoad(address + 52, 4)) : guest::LoadU32(address + 52))); }
  void set_slice_point_y_bits(uint32_t v) const { if (auto* d = direct()) { d->slice_point_y = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 52)) memory::OwnerStore(address + 52, 4, v); else guest::StoreU32(address + 52, v); }
  float slice_point_y() const { return std::bit_cast<float>(slice_point_y_bits()); }
  void set_slice_point_y(float v) const { set_slice_point_y_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t slice_point_z_address() const { return address + 56; }
  uint32_t slice_point_z_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->slice_point_z); return uint32_t((memory::IsHandle(address + 56) ? uint32_t(memory::OwnerLoad(address + 56, 4)) : guest::LoadU32(address + 56))); }
  void set_slice_point_z_bits(uint32_t v) const { if (auto* d = direct()) { d->slice_point_z = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 56)) memory::OwnerStore(address + 56, 4, v); else guest::StoreU32(address + 56, v); }
  float slice_point_z() const { return std::bit_cast<float>(slice_point_z_bits()); }
  void set_slice_point_z(float v) const { set_slice_point_z_bits(std::bit_cast<uint32_t>(v)); }
  uint32_t slice_point_w_address() const { return address + 60; }
  uint32_t slice_point_w_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->slice_point_w); return uint32_t((memory::IsHandle(address + 60) ? uint32_t(memory::OwnerLoad(address + 60, 4)) : guest::LoadU32(address + 60))); }
  void set_slice_point_w_bits(uint32_t v) const { if (auto* d = direct()) { d->slice_point_w = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 60)) memory::OwnerStore(address + 60, 4, v); else guest::StoreU32(address + 60, v); }
  float slice_point_w() const { return std::bit_cast<float>(slice_point_w_bits()); }
  void set_slice_point_w(float v) const { set_slice_point_w_bits(std::bit_cast<uint32_t>(v)); }
  // the signed distance across from the slice
  uint32_t across_address() const { return address + 64; }
  uint32_t across_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->across); return uint32_t((memory::IsHandle(address + 64) ? uint32_t(memory::OwnerLoad(address + 64, 4)) : guest::LoadU32(address + 64))); }
  void set_across_bits(uint32_t v) const { if (auto* d = direct()) { d->across = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 64)) memory::OwnerStore(address + 64, 4, v); else guest::StoreU32(address + 64, v); }
  float across() const { return std::bit_cast<float>(across_bits()); }
  void set_across(float v) const { set_across_bits(std::bit_cast<uint32_t>(v)); }
  // how far along the slice (0.0 for a zero-length slice)
  uint32_t along_address() const { return address + 68; }
  uint32_t along_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->along); return uint32_t((memory::IsHandle(address + 68) ? uint32_t(memory::OwnerLoad(address + 68, 4)) : guest::LoadU32(address + 68))); }
  void set_along_bits(uint32_t v) const { if (auto* d = direct()) { d->along = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 68)) memory::OwnerStore(address + 68, 4, v); else guest::StoreU32(address + 68, v); }
  float along() const { return std::bit_cast<float>(along_bits()); }
  void set_along(float v) const { set_along_bits(std::bit_cast<uint32_t>(v)); }
  // the vehicle's +6232, from TrackCollision::Tick
  uint32_t landing_ticks_address() const { return address + 72; }
  uint32_t landing_ticks_bits() const { if (auto* d = direct()) return d->landing_ticks; return uint32_t((memory::IsHandle(address + 72) ? uint32_t(memory::OwnerLoad(address + 72, 4)) : guest::LoadU32(address + 72))); }
  void set_landing_ticks_bits(uint32_t v) const { if (auto* d = direct()) { d->landing_ticks = v; return; } if (memory::IsHandle(address + 72)) memory::OwnerStore(address + 72, 4, v); else guest::StoreU32(address + 72, v); }
  uint32_t landing_ticks() const { if (auto* d = direct()) return d->landing_ticks; return uint32_t((memory::IsHandle(address + 72) ? uint32_t(memory::OwnerLoad(address + 72, 4)) : guest::LoadU32(address + 72))); }
  void set_landing_ticks(uint32_t v) const { if (auto* d = direct()) { d->landing_ticks = v; return; } if (memory::IsHandle(address + 72)) memory::OwnerStore(address + 72, 4, v); else guest::StoreU32(address + 72, v); }
  // the vehicle's +6236, from TrackCollision::Tick; 0.0 at the reset
  uint32_t unknown_76_address() const { return address + 76; }
  uint32_t unknown_76_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->unknown_76); return uint32_t((memory::IsHandle(address + 76) ? uint32_t(memory::OwnerLoad(address + 76, 4)) : guest::LoadU32(address + 76))); }
  void set_unknown_76_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_76 = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 76)) memory::OwnerStore(address + 76, 4, v); else guest::StoreU32(address + 76, v); }
  float unknown_76() const { return std::bit_cast<float>(unknown_76_bits()); }
  void set_unknown_76(float v) const { set_unknown_76_bits(std::bit_cast<uint32_t>(v)); }
  // the vehicle's +6240, from TrackCollision::Tick; 0 at the reset
  uint32_t unknown_80_address() const { return address + 80; }
  uint32_t unknown_80_bits() const { if (auto* d = direct()) return d->unknown_80; return uint32_t((memory::IsHandle(address + 80) ? uint32_t(memory::OwnerLoad(address + 80, 4)) : guest::LoadU32(address + 80))); }
  void set_unknown_80_bits(uint32_t v) const { if (auto* d = direct()) { d->unknown_80 = v; return; } if (memory::IsHandle(address + 80)) memory::OwnerStore(address + 80, 4, v); else guest::StoreU32(address + 80, v); }
  uint32_t unknown_80() const { if (auto* d = direct()) return d->unknown_80; return uint32_t((memory::IsHandle(address + 80) ? uint32_t(memory::OwnerLoad(address + 80, 4)) : guest::LoadU32(address + 80))); }
  void set_unknown_80(uint32_t v) const { if (auto* d = direct()) { d->unknown_80 = v; return; } if (memory::IsHandle(address + 80)) memory::OwnerStore(address + 80, 4, v); else guest::StoreU32(address + 80, v); }
  // probably the trip (km), with the update's flag
  uint32_t trip_km_address() const { return address + 84; }
  uint32_t trip_km_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->trip_km); return uint32_t((memory::IsHandle(address + 84) ? uint32_t(memory::OwnerLoad(address + 84, 4)) : guest::LoadU32(address + 84))); }
  void set_trip_km_bits(uint32_t v) const { if (auto* d = direct()) { d->trip_km = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 84)) memory::OwnerStore(address + 84, 4, v); else guest::StoreU32(address + 84, v); }
  float trip_km() const { return std::bit_cast<float>(trip_km_bits()); }
  void set_trip_km(float v) const { set_trip_km_bits(std::bit_cast<uint32_t>(v)); }
  // probably the total (km)
  uint32_t total_km_address() const { return address + 88; }
  uint32_t total_km_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->total_km); return uint32_t((memory::IsHandle(address + 88) ? uint32_t(memory::OwnerLoad(address + 88, 4)) : guest::LoadU32(address + 88))); }
  void set_total_km_bits(uint32_t v) const { if (auto* d = direct()) { d->total_km = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 88)) memory::OwnerStore(address + 88, 4, v); else guest::StoreU32(address + 88, v); }
  float total_km() const { return std::bit_cast<float>(total_km_bits()); }
  void set_total_km(float v) const { set_total_km_bits(std::bit_cast<uint32_t>(v)); }
  // probably; 80.0 at the reset
  uint32_t water_temperature_address() const { return address + 92; }
  uint32_t water_temperature_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->water_temperature); return uint32_t((memory::IsHandle(address + 92) ? uint32_t(memory::OwnerLoad(address + 92, 4)) : guest::LoadU32(address + 92))); }
  void set_water_temperature_bits(uint32_t v) const { if (auto* d = direct()) { d->water_temperature = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 92)) memory::OwnerStore(address + 92, 4, v); else guest::StoreU32(address + 92, v); }
  float water_temperature() const { return std::bit_cast<float>(water_temperature_bits()); }
  void set_water_temperature(float v) const { set_water_temperature_bits(std::bit_cast<uint32_t>(v)); }
  // probably; 80.0 at the reset
  uint32_t oil_temperature_address() const { return address + 96; }
  uint32_t oil_temperature_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->oil_temperature); return uint32_t((memory::IsHandle(address + 96) ? uint32_t(memory::OwnerLoad(address + 96, 4)) : guest::LoadU32(address + 96))); }
  void set_oil_temperature_bits(uint32_t v) const { if (auto* d = direct()) { d->oil_temperature = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 96)) memory::OwnerStore(address + 96, 4, v); else guest::StoreU32(address + 96, v); }
  float oil_temperature() const { return std::bit_cast<float>(oil_temperature_bits()); }
  void set_oil_temperature(float v) const { set_oil_temperature_bits(std::bit_cast<uint32_t>(v)); }
  // 1.0 at the reset; from Vehicle::EngineTorque, +104 and the oil's temperature (meaning not known)
  uint32_t engine_output_address() const { return address + 100; }
  uint32_t engine_output_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->engine_output); return uint32_t((memory::IsHandle(address + 100) ? uint32_t(memory::OwnerLoad(address + 100, 4)) : guest::LoadU32(address + 100))); }
  void set_engine_output_bits(uint32_t v) const { if (auto* d = direct()) { d->engine_output = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 100)) memory::OwnerStore(address + 100, 4, v); else guest::StoreU32(address + 100, v); }
  float engine_output() const { return std::bit_cast<float>(engine_output_bits()); }
  void set_engine_output(float v) const { set_engine_output_bits(std::bit_cast<uint32_t>(v)); }
  // the car data's +1420 (the power curve's +1048)
  uint32_t torque_scale_address() const { return address + 104; }
  uint32_t torque_scale_bits() const { if (auto* d = direct()) return std::bit_cast<uint32_t>(d->torque_scale); return uint32_t((memory::IsHandle(address + 104) ? uint32_t(memory::OwnerLoad(address + 104, 4)) : guest::LoadU32(address + 104))); }
  void set_torque_scale_bits(uint32_t v) const { if (auto* d = direct()) { d->torque_scale = std::bit_cast<float>(v); return; } if (memory::IsHandle(address + 104)) memory::OwnerStore(address + 104, 4, v); else guest::StoreU32(address + 104, v); }
  float torque_scale() const { return std::bit_cast<float>(torque_scale_bits()); }
  void set_torque_scale(float v) const { set_torque_scale_bits(std::bit_cast<uint32_t>(v)); }
};

// embedded; measure: PowerCurve
struct PowerCurve : View {
  using View::View;
  static constexpr uint32_t kSize = 1064;
  // PowerCurve::Build's read of entry i - 2's torque for a point below 0.01, met at i = 0 (before the curve)
  float back_2_torque() const { return guest::LoadFloat(address + -28); }
  void set_back_2_torque(float v) const { guest::StoreFloat(address + -28, v); }
  uint32_t back_2_torque_address() const { return address + -28; }
  // entry i - 1's torque, the same way
  float back_1_torque() const { return guest::LoadFloat(address + -12); }
  void set_back_1_torque(float v) const { guest::StoreFloat(address + -12, v); }
  uint32_t back_1_torque_address() const { return address + -12; }
  // 32 entries of 16 bytes: +0 the rpm ((i + 1) x 400), +4 the torque, +8 the power, +12 cleared
  uint32_t entries_address() const { return address + 0; }
  // 32 entries after the peak's shift (the same fields)
  uint32_t shifted_address() const { return address + 512; }
  // the peak power's entry
  uint32_t peak_index() const { return guest::LoadU32(address + 1024); }
  void set_peak_index(uint32_t v) const { guest::StoreU32(address + 1024, v); }
  uint32_t peak_index_address() const { return address + 1024; }
  // the points counted (at 0.01 or more)
  uint32_t count() const { return guest::LoadU32(address + 1028); }
  void set_count(uint32_t v) const { guest::StoreU32(address + 1028, v); }
  uint32_t count_address() const { return address + 1028; }
  // how far the peak may move down (100 rpm steps, at least -20)
  int32_t peak_below() const { return int32_t(guest::LoadU32(address + 1032)); }
  void set_peak_below(int32_t v) const { guest::StoreU32(address + 1032, uint32_t(v)); }
  uint32_t peak_below_address() const { return address + 1032; }
  // how far up (at most 20)
  int32_t peak_above() const { return int32_t(guest::LoadU32(address + 1036)); }
  void set_peak_above(int32_t v) const { guest::StoreU32(address + 1036, uint32_t(v)); }
  uint32_t peak_above_address() const { return address + 1036; }
  // 800.0
  float low_rpm() const { return guest::LoadFloat(address + 1040); }
  void set_low_rpm(float v) const { guest::StoreFloat(address + 1040, v); }
  uint32_t low_rpm_address() const { return address + 1040; }
  // the car data's +1280
  float high_rpm() const { return guest::LoadFloat(address + 1044); }
  void set_high_rpm(float v) const { guest::StoreFloat(address + 1044, v); }
  uint32_t high_rpm_address() const { return address + 1044; }
  // the car data's +1420
  float torque_scale() const { return guest::LoadFloat(address + 1048); }
  void set_torque_scale(float v) const { guest::StoreFloat(address + 1048, v); }
  uint32_t torque_scale_address() const { return address + 1048; }
  // the shifted peak's rpm
  float peak_rpm() const { return guest::LoadFloat(address + 1052); }
  void set_peak_rpm(float v) const { guest::StoreFloat(address + 1052, v); }
  uint32_t peak_rpm_address() const { return address + 1052; }
  // the largest power after the shift
  float most_power() const { return guest::LoadFloat(address + 1056); }
  void set_most_power(float v) const { guest::StoreFloat(address + 1056, v); }
  uint32_t most_power_address() const { return address + 1056; }
  float most_power_rpm() const { return guest::LoadFloat(address + 1060); }
  void set_most_power_rpm(float v) const { guest::StoreFloat(address + 1060, v); }
  uint32_t most_power_rpm_address() const { return address + 1060; }
};

// embedded; measure: PowerCurve::FromEngine.r4
struct PowerCurveEngine : View {
  using View::View;
  static constexpr uint32_t kSize = 156;
  // the car data's +1280: the curve's +1044
  float high_rpm() const { return guest::LoadFloat(address + 12); }
  void set_high_rpm(float v) const { guest::StoreFloat(address + 12, v); }
  uint32_t high_rpm_address() const { return address + 12; }
  // the torque curve (PowerCurvePoints, the car data's +1292)
  uint32_t torque_points_address() const { return address + 24; }
};

// embedded; measure: PowerCurve::FromEngine.r4@+24
struct PowerCurvePoints : View {
  using View::View;
  static constexpr uint32_t kSize = 132;
  // 32 floats, the torque at (i + 1) x 400 rpm (relative)
  uint32_t points_address() const { return address + 0; }
  // the car data's +1420
  float torque_scale() const { return guest::LoadFloat(address + 128); }
  void set_torque_scale(float v) const { guest::StoreFloat(address + 128, v); }
  uint32_t torque_scale_address() const { return address + 128; }
};

// embedded; measure: CameraCurve::Load.r3
struct VehicleCameraCurve : View {
  using View::View;
  static constexpr uint32_t kSize = 724;
  // 90 floats from 0x82600EE8 + 360 x the index
  uint32_t values_address() const { return address + 0; }
  // 90 floats set to 0.0
  uint32_t cleared_address() const { return address + 360; }
  // Load's r5
  uint32_t unknown_720() const { return guest::LoadU32(address + 720); }
  void set_unknown_720(uint32_t v) const { guest::StoreU32(address + 720, v); }
  uint32_t unknown_720_address() const { return address + 720; }
};

// embedded; measure: RigidBody::Position.ret
struct VehicleBodyPosition : View {
  using View::View;
  static constexpr uint32_t kSize = 16;
  float x() const { return guest::LoadFloat(address + 0); }
  void set_x(float v) const { guest::StoreFloat(address + 0, v); }
  uint32_t x_address() const { return address + 0; }
  // x and y copied as one doubleword
  uint64_t xy() const { return guest::LoadU64(address + 0); }
  void set_xy(uint64_t v) const { guest::StoreU64(address + 0, v); }
  uint32_t xy_address() const { return address + 0; }
  float y() const { return guest::LoadFloat(address + 4); }
  void set_y(float v) const { guest::StoreFloat(address + 4, v); }
  uint32_t y_address() const { return address + 4; }
  float z() const { return guest::LoadFloat(address + 8); }
  void set_z(float v) const { guest::StoreFloat(address + 8, v); }
  uint32_t z_address() const { return address + 8; }
  // z and w copied as one doubleword
  uint64_t zw() const { return guest::LoadU64(address + 8); }
  void set_zw(uint64_t v) const { guest::StoreU64(address + 8, v); }
  uint32_t zw_address() const { return address + 8; }
  float w() const { return guest::LoadFloat(address + 12); }
  void set_w(float v) const { guest::StoreFloat(address + 12, v); }
  uint32_t w_address() const { return address + 12; }
};

// embedded; measure: Matrix::FromRows.r4, Matrix::FromRows.r5, Matrix::FromRows.r6, Matrix::FromRows.r7
struct VehicleMatrixRow : View {
  using View::View;
  static constexpr uint32_t kSize = 16;
  uint32_t x_bits() const { return guest::LoadU32(address + 0); }
  void set_x_bits(uint32_t v) const { guest::StoreU32(address + 0, v); }
  uint32_t x_bits_address() const { return address + 0; }
  uint32_t y_bits() const { return guest::LoadU32(address + 4); }
  void set_y_bits(uint32_t v) const { guest::StoreU32(address + 4, v); }
  uint32_t y_bits_address() const { return address + 4; }
  uint32_t z_bits() const { return guest::LoadU32(address + 8); }
  void set_z_bits(uint32_t v) const { guest::StoreU32(address + 8, v); }
  uint32_t z_bits_address() const { return address + 8; }
  uint32_t w_bits() const { return guest::LoadU32(address + 12); }
  void set_w_bits(uint32_t v) const { guest::StoreU32(address + 12, v); }
  uint32_t w_bits_address() const { return address + 12; }
};

// embedded; measure: TrackPosition::Copy.r4
struct VehicleTrackPositionSource : View {
  using View::View;
  static constexpr uint32_t kSize = 84;
  // the mesh section
  uint16_t section() const { return guest::LoadU16(address + 0); }
  void set_section(uint16_t v) const { guest::StoreU16(address + 0, v); }
  uint32_t section_address() const { return address + 0; }
  uint16_t slice() const { return guest::LoadU16(address + 2); }
  void set_slice(uint16_t v) const { guest::StoreU16(address + 2, v); }
  uint32_t slice_address() const { return address + 2; }
  uint16_t route_section() const { return guest::LoadU16(address + 4); }
  void set_route_section(uint16_t v) const { guest::StoreU16(address + 4, v); }
  uint32_t route_section_address() const { return address + 4; }
  uint16_t route_slice() const { return guest::LoadU16(address + 6); }
  void set_route_slice(uint16_t v) const { guest::StoreU16(address + 6, v); }
  uint32_t route_slice_address() const { return address + 6; }
  // the point (+16 to +31) as doublewords
  uint64_t point_xy() const { return guest::LoadU64(address + 16); }
  void set_point_xy(uint64_t v) const { guest::StoreU64(address + 16, v); }
  uint32_t point_xy_address() const { return address + 16; }
  uint64_t point_zw() const { return guest::LoadU64(address + 24); }
  void set_point_zw(uint64_t v) const { guest::StoreU64(address + 24, v); }
  uint32_t point_zw_address() const { return address + 24; }
  // the three vectors after it (+32 to +79), probably the normal and others
  uint64_t vector2_xy() const { return guest::LoadU64(address + 32); }
  void set_vector2_xy(uint64_t v) const { guest::StoreU64(address + 32, v); }
  uint32_t vector2_xy_address() const { return address + 32; }
  uint64_t vector2_zw() const { return guest::LoadU64(address + 40); }
  void set_vector2_zw(uint64_t v) const { guest::StoreU64(address + 40, v); }
  uint32_t vector2_zw_address() const { return address + 40; }
  uint64_t vector3_xy() const { return guest::LoadU64(address + 48); }
  void set_vector3_xy(uint64_t v) const { guest::StoreU64(address + 48, v); }
  uint32_t vector3_xy_address() const { return address + 48; }
  uint64_t vector3_zw() const { return guest::LoadU64(address + 56); }
  void set_vector3_zw(uint64_t v) const { guest::StoreU64(address + 56, v); }
  uint32_t vector3_zw_address() const { return address + 56; }
  uint64_t vector4_xy() const { return guest::LoadU64(address + 64); }
  void set_vector4_xy(uint64_t v) const { guest::StoreU64(address + 64, v); }
  uint32_t vector4_xy_address() const { return address + 64; }
  uint64_t vector4_zw() const { return guest::LoadU64(address + 72); }
  void set_vector4_zw(uint64_t v) const { guest::StoreU64(address + 72, v); }
  uint32_t vector4_zw_address() const { return address + 72; }
  // copied (meaning: collision-world.toml's)
  uint16_t half_80() const { return guest::LoadU16(address + 80); }
  void set_half_80(uint16_t v) const { guest::StoreU16(address + 80, v); }
  uint32_t half_80_address() const { return address + 80; }
  uint16_t half_82() const { return guest::LoadU16(address + 82); }
  void set_half_82(uint16_t v) const { guest::StoreU16(address + 82, v); }
  uint32_t half_82_address() const { return address + 82; }
};

// embedded; measure: VehicleStatus::Update.r5
struct VehicleCarObject : View {
  using View::View;
  static constexpr uint32_t kSize = 1668;
  uint32_t engine_stage() const { return guest::LoadU32(address + 1656); }
  void set_engine_stage(uint32_t v) const { guest::StoreU32(address + 1656, v); }
  uint32_t engine_stage_address() const { return address + 1656; }
  uint32_t engine_part() const { return guest::LoadU32(address + 1664); }
  void set_engine_part(uint32_t v) const { guest::StoreU32(address + 1664, v); }
  uint32_t engine_part_address() const { return address + 1664; }
};

// embedded; measure: sub_820FA8F8.r3
struct VehicleRoutePoint : View {
  using View::View;
  static constexpr uint32_t kSize = 12;
  float x() const { return guest::LoadFloat(address + 0); }
  void set_x(float v) const { guest::StoreFloat(address + 0, v); }
  uint32_t x_address() const { return address + 0; }
  float y() const { return guest::LoadFloat(address + 4); }
  void set_y(float v) const { guest::StoreFloat(address + 4, v); }
  uint32_t y_address() const { return address + 4; }
  float z() const { return guest::LoadFloat(address + 8); }
  void set_z(float v) const { guest::StoreFloat(address + 8, v); }
  uint32_t z_address() const { return address + 8; }
};

// The image words docs/functions/vehicle.md's code uses.
struct VehicleGlobals {
  // the seven 6,272-byte vehicles' block (a pointer)
  static uint32_t vehicles() { return guest::LoadU32(0x826C2E34u); }
  static void set_vehicles(uint32_t v) { guest::StoreU32(0x826C2E34u, v); }
  static constexpr uint32_t vehicles_address() { return 0x826C2E34u; }
  // Vehicle::SlipWheelValue's threshold (its f1 / 3.6, set once)
  static float slip_threshold() { return guest::LoadFloat(0x826C2E38u); }
  static void set_slip_threshold(float v) { guest::StoreFloat(0x826C2E38u, v); }
  static constexpr uint32_t slip_threshold_address() { return 0x826C2E38u; }
  // bit 0x1: the threshold set
  static uint32_t slip_flag() { return guest::LoadU32(0x826C2E3Cu); }
  static void set_slip_flag(uint32_t v) { guest::StoreU32(0x826C2E3Cu, v); }
  static constexpr uint32_t slip_flag_address() { return 0x826C2E3Cu; }
  // the course's route (a pointer; +12 its section table)
  static uint32_t route() { return guest::LoadU32(0x826C5B10u); }
  static void set_route(uint32_t v) { guest::StoreU32(0x826C5B10u, v); }
  static constexpr uint32_t route_address() { return 0x826C5B10u; }
  // the racers' car input records (a pointer a racer, by the racer's low byte)
  static constexpr uint32_t input_records_address() { return 0x826C5B30u; }
  // 1/60, in .data (the physics step)
  static float step_seconds() { return guest::LoadFloat(0x82601838u); }
  static void set_step_seconds(float v) { guest::StoreFloat(0x82601838u, v); }
  static constexpr uint32_t step_seconds_address() { return 0x82601838u; }
  // four camera curves of 90 floats, .data
  static constexpr uint32_t camera_curves_address() { return 0x82600EE8u; }
  // the surface grip's scale, .data
  static float grip_scale() { return guest::LoadFloat(0x82601488u); }
  static void set_grip_scale(float v) { guest::StoreFloat(0x82601488u, v); }
  static constexpr uint32_t grip_scale_address() { return 0x82601488u; }
  // the tire types' first factor pairs (8 bytes a type), .data
  static constexpr uint32_t grip_pairs_a_address() { return 0x826014A0u; }
  // the second factor pairs, .data
  static constexpr uint32_t grip_pairs_b_address() { return 0x82601560u; }
  // nine floats a tire type (by surface, probably), .data
  static constexpr uint32_t grip_records_address() { return 0x82601580u; }
  // the constant fourth row of Vehicle::PlaceOnRoute's matrix
  static constexpr uint32_t last_row_address() { return 0x826382D0u; }
};

}  // namespace schema
