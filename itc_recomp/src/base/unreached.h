// A named stop for game functions never reached in play whose bodies were
// taken out (most recorded into the 360 command list, gone with the shader
// rework's step 5, docs/archived_docs/shader-rework.md): reaching one logs which and
// stops the program, so a draw can't go missing silently.

#pragma once

namespace base {

// Logs that `what` (a function's name and address) was reached and stops.
[[noreturn]] void Unreached(const char* what);

}  // namespace base
