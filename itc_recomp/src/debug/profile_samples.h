// Diagnostics (--profile_samples=<file>): a sampling profiler inside the
// game, for machines with nothing installed to profile with (an Athlon II on
// Windows 7; the Thor under DroidDeck, where Android keeps perf from apps).
// On Windows, about 1,000 times a second each busy thread of the process is
// suspended, its instruction pointer and call stack read and the thread
// resumed. On Linux each thread gets a timer on its own CPU clock that
// signals it as it runs (profile_samples.cpp's Linux part). The counts, by
// thread, second and stack, go to <file> with the loaded modules to name
// them. itc_recomp/tools/samples_report.py reads it with the build's map
// (Windows) or executable (Linux) (docs/archived_docs/windows.md, "Sampling on the
// player's machine").

#pragma once

#include <string_view>

namespace debug {

// Starts the sampler thread if --profile_samples is set.
void ProfileSamples_Start();

// Stops it and writes what's left, at shutdown.
void ProfileSamples_Stop();

// Names the calling thread in the samples file (and nowhere else): our
// threads call it as they start, as Windows 7 has no thread descriptions.
// Safe from any thread at any time; cheap; up to 128 threads are kept.
void NameCurrentThread(std::string_view name);

}  // namespace debug
