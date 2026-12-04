// Diagnostics (--profile_samples=<file>, Windows only): a sampling profiler
// inside the game, for machines with nothing installed to profile with (an
// Athlon II on Windows 7). About 1,000 times a second each busy thread of
// the process is suspended, its instruction pointer read and the thread
// resumed; the counts, by thread, second and address, go to <file> with the
// loaded modules (and their exports) to name them.
// itc_recomp/tools/samples_report.py reads it with the build's map
// (docs/windows.md, "Sampling on the player's machine").

#pragma once

#include <string_view>

namespace debug {

// Starts the sampler thread if --profile_samples is set (on Linux, logs
// once that it's Windows only).
void ProfileSamples_Start();

// Stops it and writes what's left, at shutdown.
void ProfileSamples_Stop();

// Names the calling thread in the samples file (and nowhere else): our
// threads call it as they start, as Windows 7 has no thread descriptions.
// Safe from any thread at any time; cheap; up to 128 threads are kept.
void NameCurrentThread(std::string_view name);

}  // namespace debug
