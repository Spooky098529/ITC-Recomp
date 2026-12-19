// The unit tests' environment (docs/archived_docs/unit-tests.md, "The environment"): what
// the physics needs before any test, set up once by the test main as the
// game's start-up does (src/app/main.cpp, app/start_up.cpp): the memory
// blocks (memory::g_heap, g_image and the physical memory, the handles'
// table), the image's data copied to 0x82000000 (the .rdata constants
// rdata::Float and guest::Load read, the .data tables such as the tires'
// magic formula coefficients at 0x82600D00 and 0x82600D10), the process
// heap's word (operator new and malloc refuse without it), a stack for the
// frames the physics' functions take (memory::t_stack, as our threads set
// it), the collision world (CollisionWorld::Setup, its ground callback the
// game's) and the seven vehicles (Vehicles::Create, the block at
// 0x826C2E34).

#pragma once

#include <cstdint>

namespace unit_tests {

// Once, before the first test (RunTests calls it).
void SetUpEnvironment();

// Around each test: before, delta time's state cleared (no DeltaStepScope
// open, the per-vehicle DeltaStepState map empty, the collision world's
// share 1.0, the latched input edges dropped) and the ground flat; after,
// every vehicle's physics destroyed (its body, box and collision object back
// to the world's free list), so the next test starts from no cars.
void BeginTest();
void EndTest();

// A stack frame for the physics' `frame` arguments (the original's r1 after
// its stwu): 32 KiB below the stack's top, with 32 KiB above it (callers'
// frames read up to +1200) and the rest below for callees. Every frame a
// test passes can be this one: the functions' temporaries are written
// before they're read.
uint32_t Frame();

// The stack's range (for tests that want their own frames).
uint32_t StackStart();
uint32_t StackBytes();

}  // namespace unit_tests
