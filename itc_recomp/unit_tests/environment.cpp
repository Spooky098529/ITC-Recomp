// See environment.h.

#include "unit_tests/environment.h"

#include "unit_tests/fixtures.h"
#include "unit_tests/stubs.h"

#include "base/log.h"
#include "car_physics/car_physics.h"
#include "car_physics/step_scale.h"
#include "guest.h"
#include "image/image.h"
#include "memory/heap.h"
#include "memory/mapping.h"
#include "schema/car_physics.h"
#include "schema/heap.h"
#include "vehicle/vehicle.h"

#include <cstdio>
#include <cstdlib>

namespace unit_tests {

namespace {

constexpr uint32_t kStackBytes = 1u << 20;
uint32_t g_stack = 0;

[[noreturn]] void Stop(const char* what) {
  std::fprintf(stderr, "unit tests: the environment's set-up failed: %s\n", what);
  std::exit(3);
}

}  // namespace

void SetUpEnvironment() {
  // Errors (a NoBlock's "an access at ... in no block", the physics' own) on
  // stderr; nothing below them.
  base::StartLogFile("/dev/stderr", "error");
  if (!memory::MapGuest()) {
    Stop("memory::MapGuest");
  }
  image::CopyInto();
  // GetProcessHeap's word (made at boot by sub_82297C08): any non-zero
  // handle; operator new and malloc go to our allocation layer.
  schema::HeapGlobals::set_process_heap(uint32_t(0x00000BEEu));
  // The main thread's stack, as threads.cpp sets it (its bytes found by
  // guest.h without the handles' lookup).
  g_stack = memory::AllocPages(kStackBytes, 4096);
  if (g_stack == 0) {
    Stop("the stack");
  }
  memory::t_stack = {g_stack, kStackBytes, guest::Pointer(g_stack)};
  // The collision world (CollisionWorld::Setup: 50 objects, 1,000 pairs, 100
  // contacts, the ground callback TrackCollision::GroundCallback).
  uint32_t r3 = 0;
  if (!car_physics::CollisionWorldSetup(&r3)) {
    Stop("CollisionWorld::Setup");
  }
  // The seven vehicles (Vehicles::Create: [0x826C2E34] the block).
  if (!vehicle::VehiclesCreate(Frame())) {
    Stop("Vehicles::Create");
  }
}

void BeginTest() {
  car_physics::g_delta_step = false;
  car_physics::g_world_share = 1.0;
  car_physics::g_world_pairs_owed = 0.0;
  car_physics::g_pairs_share = 1.0;
  car_physics::DeltaStepStates().clear();
  vehicle::VehicleClearInputEdges();
  ResetGround();
}

void EndTest() {
  DestroyAllCars();
  BeginTest();
}

uint32_t Frame() {
  return g_stack + kStackBytes - 32768;
}

uint32_t StackStart() {
  return g_stack;
}

uint32_t StackBytes() {
  return kStackBytes;
}

}  // namespace unit_tests
