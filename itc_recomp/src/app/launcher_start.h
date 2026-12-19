// itc.toml's first_time_launch (docs/archived_docs/launcher.md): the settings window,
// itcconfig, started in the game's place.

#pragma once

#include <filesystem>

namespace app {

// Starts itcconfig (next to the executable), giving it this process's
// arguments after "--" to pass back when it starts the game. Linux: it
// replaces this process (returns only when it couldn't). Windows: it's
// started beside this one, and true says so (the caller then exits). False
// when it isn't there or didn't start: the game starts as usual.
bool StartLauncher(const std::filesystem::path& exe_dir, int argc, char* argv[]);

}  // namespace app
