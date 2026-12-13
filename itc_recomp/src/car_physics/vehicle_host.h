// The records inside a vehicle reached as host structs (the host-order
// plan's wave C): the seven vehicles are one host array
// (schema::Vehicle::NewArray, Vehicles::Create), in the host's order, with
// their wheels, axles, steering record, car data (and its axle records) and
// status embedded at the 360's offsets. A view of an embedded record goes by
// address through the vehicle's layout on every access (memory::OwnerLoad);
// these find the record's struct once, through the handle's entry (inline),
// and the code reads and writes its members.
//
// Every record these are given is one of the vehicles' (an interior value of
// the array's handle). Anything else stops the program, named.

#pragma once

#include "memory/handles.h"
#include "schema/car_physics.h"
#include "schema/vehicle.h"
#include "vehicle_accessors/vectors.h"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace car_physics {

[[noreturn]] void NotInVehicle(uint32_t address, const char* type);

template <typename Data>
inline Data* InVehicle(uint32_t address, const char* type) {
  memory::HandleInfo info;
  if (memory::DescribeHandle(address, &info) && info.layout == &schema::kVehicleLayout)
      [[likely]] {
    return reinterpret_cast<Data*>(static_cast<uint8_t*>(info.object) + info.offset);
  }
  NotInVehicle(address, type);
}

// The record's host struct when `address` is inside one of the vehicles,
// else nullptr (for readers in other areas that may be handed something
// else, which then go through the record's view as before).
template <typename Data>
inline Data* TryInVehicle(uint32_t address) {
  memory::HandleInfo info;
  if (memory::DescribeHandle(address, &info) && info.layout == &schema::kVehicleLayout)
      [[likely]] {
    return reinterpret_cast<Data*>(static_cast<uint8_t*>(info.object) + info.offset);
  }
  return nullptr;
}

// The vehicle's own struct (its handle, one of the array's elements).
inline schema::VehicleData* HVehicle(uint32_t vehicle) {
  return InVehicle<schema::VehicleData>(vehicle, "Vehicle");
}
inline schema::VehicleWheelData* HWheel(uint32_t wheel) {
  return InVehicle<schema::VehicleWheelData>(wheel, "VehicleWheel");
}
inline schema::VehicleAxleData* HAxle(uint32_t axle) {
  return InVehicle<schema::VehicleAxleData>(axle, "VehicleAxle");
}
inline schema::SteerRecordData* HSteer(uint32_t record) {
  return InVehicle<schema::SteerRecordData>(record, "SteerRecord");
}
inline schema::CarDataData* HCarData(uint32_t data) {
  return InVehicle<schema::CarDataData>(data, "CarData");
}
inline schema::CarDataAxleData* HCarDataAxle(uint32_t axle) {
  return InVehicle<schema::CarDataAxleData>(axle, "CarDataAxle");
}
inline schema::VehicleStatusData* HStatus(uint32_t status) {
  return InVehicle<schema::VehicleStatusData>(status, "VehicleStatus");
}

// The member of type T `bytes` past `first` (a run of lone fields of one
// type: the wheel accumulators, the wheels' axle words, a record's f32 at a
// computed offset). Only where the field there is a T in the host's order.
template <typename T>
inline T& HAt(T& first, uint32_t bytes) {
  return *reinterpret_cast<T*>(reinterpret_cast<uint8_t*>(&first) + bytes);
}
template <typename T>
inline const T& HAt(const T& first, uint32_t bytes) {
  return *reinterpret_cast<const T*>(reinterpret_cast<const uint8_t*>(&first) + bytes);
}
// The f32 at `offset` in a record's host struct (a host-order f32 field
// there).
template <typename Data>
inline float& HFloat(Data* d, uint32_t offset) {
  return *reinterpret_cast<float*>(reinterpret_cast<uint8_t*>(d) + offset);
}

// The handle address of a byte inside the vehicles' array (a vehicle, one of
// its records or a field of one, held by pointer): the array's handle (the
// word at 0x826C2E34) plus the byte's offset from the array's start, the
// inverse of InVehicle. Only for calls that still take addresses (lifted
// code, other areas' address-only functions, interpolation-noted matrix
// calls, words stored in the 360 layout).
inline uint32_t VehicleAddressOf(const void* p) {
  const uint32_t block = schema::VehicleGlobals::vehicles();
  const auto* base = reinterpret_cast<const uint8_t*>(HVehicle(block));
  const auto offset = static_cast<const uint8_t*>(p) - base;
  if (offset < 0 || offset >= std::ptrdiff_t(7 * sizeof(schema::VehicleData))) [[unlikely]] {
    NotInVehicle(block, "a pointer outside the vehicles");
  }
  return block + uint32_t(offset);
}

// The records embedded in a vehicle, from its struct (no lookup).
inline schema::VehicleWheelData* HWheelOf(schema::VehicleData* h, uint32_t w) {
  return reinterpret_cast<schema::VehicleWheelData*>(h->wheels + 368 * w);
}
inline schema::VehicleAxleData* HFrontAxleOf(schema::VehicleData* h) {
  return reinterpret_cast<schema::VehicleAxleData*>(h->front_axle);
}
inline schema::VehicleAxleData* HRearAxleOf(schema::VehicleData* h) {
  return reinterpret_cast<schema::VehicleAxleData*>(h->rear_axle);
}
// The vehicle's steering record (+2988).
inline schema::SteerRecordData* HSteerOf(schema::VehicleData* h) {
  return reinterpret_cast<schema::SteerRecordData*>(h->steer_record);
}
// The car data's axle records (+336, +608), from its struct (no lookup).
inline schema::CarDataAxleData* HCarDataFrontAxleOf(schema::CarDataData* cd) {
  return reinterpret_cast<schema::CarDataAxleData*>(cd->front_axle);
}
inline schema::CarDataAxleData* HCarDataRearAxleOf(schema::CarDataData* cd) {
  return reinterpret_cast<schema::CarDataAxleData*>(cd->rear_axle);
}

// The car data's word at `offset` (its bits, as vector_library::LoadWord
// gives them at data + offset), for its tables read at computed offsets:
// inside [180, 276), [880, 1604) and [1608, 1832) every field is a lone
// 4-byte one in the host's order (the axle table, the wheel setups, the
// torque curve, the gear tables, the shift times and rates), read in place;
// anything else through LoadWord.
constexpr bool CarDataLoneWord(uint32_t offset) {
  return (offset >= 880 && offset < 1604) || (offset >= 180 && offset < 276) ||
         (offset >= 1608 && offset < 1832);
}
inline uint32_t CarDataWord(const schema::CarDataData* cd, uint32_t data, uint32_t offset) {
  if (CarDataLoneWord(offset) && (offset & 3) == 0) [[likely]] {
    uint32_t v;
    std::memcpy(&v, reinterpret_cast<const uint8_t*>(cd) + offset, 4);
    return v;
  }
  return vector_library::LoadWord(data + offset);
}
// The same stored (StoreWord's word).
inline void SetCarDataWord(schema::CarDataData* cd, uint32_t data, uint32_t offset,
                           uint32_t value) {
  if (CarDataLoneWord(offset) && (offset & 3) == 0) [[likely]] {
    std::memcpy(reinterpret_cast<uint8_t*>(cd) + offset, &value, 4);
    return;
  }
  vector_library::StoreWord(data + offset, value);
}
inline double CarDataFloat(const schema::CarDataData* cd, uint32_t data, uint32_t offset) {
  return double(std::bit_cast<float>(CarDataWord(cd, data, offset)));
}

// A record's host-order vector (four lone f32 fields from `x`: `&d->name_x`)
// or matrix (sixteen from `m00`) as the vector library's host types, loaded
// and stored by value through memcpy (the compiler sees the bytes copied, so
// these and the struct's float members can be mixed). The bits are the
// guest's words at the field's address (LoadVector and StoreVector there).
inline vector_library::Vector HVec(const float& x) {
  vector_library::Vector v;
  std::memcpy(&v, &x, sizeof(v));
  return v;
}
inline void SetHVec(float& x, const vector_library::Vector& v) {
  std::memcpy(&x, &v, sizeof(v));
}
inline vector_library::Mat4 HMat(const float& m00) {
  vector_library::Mat4 m;
  std::memcpy(&m, &m00, sizeof(m));
  return m;
}
inline void SetHMat(float& m00, const vector_library::Mat4& m) {
  std::memcpy(&m00, &m, sizeof(m));
}
// Vec3::AddTo on a host vector with `b` held on the host (vl::AddValue's
// steps on its address, with out and a the same): x, y and z summed, w 1.0.
inline void AddToHVec(float& x, const vector_library::Vector& b) {
  vector_library::Vector v = HVec(x);
  vector_library::Vec3AddTo(v, b);
  SetHVec(x, v);
}
// Vec4::Copy between two host vectors (four words' bits).
inline void CopyHVec(float& to_x, const float& from_x) {
  vector_library::RunningVec4Copy();
  std::memmove(&to_x, &from_x, sizeof(vector_library::Vector));
}
// A host-order f32 member's word (its bits), and a word stored into one (an
// lfs then stfs keeps the bits: CopyWord, StoreBits).
inline uint32_t HBits(const float& f) {
  return std::bit_cast<uint32_t>(f);
}
inline void SetHBits(float& f, uint32_t bits) {
  f = std::bit_cast<float>(bits);
}

}  // namespace car_physics
