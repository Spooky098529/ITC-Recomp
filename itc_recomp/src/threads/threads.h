// Our threads, sync and TLS for the game (E1: docs/archived_docs/rexglue-removal.md,
// "E1: the plan"): what other code needs of src/threads/.

#pragma once

#include <cstdint>
#include <functional>
#include <thread>

#include "lifted/lifted.h"

namespace threads {

// A host thread of ours for our own code that runs game code (native
// audio's mixer thread): `body` gets the call arguments with r1 at a stack
// of `stack_size` and r13 our per-thread block. `name` is for the log.
std::thread StartThread(uint32_t stack_size, const char* name,
                        std::function<void(lifted::Args)> body);

// The game's main thread as one of ours (in place of the SDK's
// PrepareModuleLaunch): `entry` (our start-up, xstart's) run on a host
// thread with a stack of `stack_size` and our per-thread block; joinable.
std::thread StartMainThread(uint32_t stack_size, lifted::Entry entry);

// --native_threads: our answers to the thread, sync and TLS imports.
bool Enabled();

// The per-thread block (r13) of the calling host thread when it's one of
// our threads (threads/threads.cpp), for native code that has no r13 to
// hand; 0 on other threads (the main thread, still the SDK's).
uint32_t CurrentPcr();

// Sets the calling thread's CPU number (its per-thread block's byte at
// +268, as KeSetAffinityThread does); nothing on a thread not ours.
void SetCurrentCpu(uint8_t cpu);

// A kernel spin lock (the word at `lock`) taken and released as our
// KeAcquireSpinLockAtRaisedIrql and KeReleaseSpinLockFromRaisedIrql answer
// (threads/spin_locks.cpp), for native code that takes the game's locks
// itself: `pcr` is the taking thread's r13, kept in the word as its owner.
// Returns the times the thread yielded before taking it.
uint32_t AcquireSpinLock(uint32_t lock, uint32_t pcr);
void ReleaseSpinLock(uint32_t lock);

// A game critical section (the struct at `address`) entered and left as our
// RtlEnterCriticalSection and RtlLeaveCriticalSection answer
// (threads/critical_sections.cpp; both answer r3 0), for native code that
// takes the game's locks itself without building a call's arguments: `pcr`
// is the entering thread's r13 (its [+256] the owner). Only while Enabled().
void EnterCriticalSectionAt(uint32_t address, uint32_t pcr);
void LeaveCriticalSectionAt(uint32_t address);

// The thread ID game code reads ([[r13 + 256] + 0x14C]) of the calling
// thread when it's ours; 0 otherwise.
uint32_t CurrentThreadIdIfOurs();

}  // namespace threads
