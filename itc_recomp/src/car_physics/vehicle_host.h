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

#include <cstdint>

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

}  // namespace car_physics
