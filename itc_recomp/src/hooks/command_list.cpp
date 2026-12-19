// The graphics library's command list (docs/functions/command-list.md) is
// gone (docs/archived_docs/shader-rework.md, step 5): the game's draws go into our lists
// (src/draws/), and nothing records into it or replays it. Its functions'
// entries stay only for the lifted originals that still name them
// (lifted/originals.cpp, behind native ports, never run in play): each
// stops the program, named.

#include "hooks/native_entry.h"

#include "base/unreached.h"

#define ITC_COMMAND_LIST_GONE(address, name)                          \
  ITC_NATIVE_ENTRY_ALWAYS(address) {                                  \
    base::Unreached("sub_" #address " CommandList::" name " (the command list is gone)"); \
  }

ITC_COMMAND_LIST_GONE(8258C960, "CommandList")
ITC_COMMAND_LIST_GONE(8258C9C0, "Flip")
ITC_COMMAND_LIST_GONE(8258C998, "BeginTick")
ITC_COMMAND_LIST_GONE(8258C9D0, "OpenChunk")
ITC_COMMAND_LIST_GONE(8258CA50, "CloseChunk")
ITC_COMMAND_LIST_GONE(8258CA88, "ChunkSlots")
ITC_COMMAND_LIST_GONE(8258CAA0, "AllocateSlots")
ITC_COMMAND_LIST_GONE(8258CB08, "AllocateVertices")
ITC_COMMAND_LIST_GONE(8258CB98, "AllocateBytes")
ITC_COMMAND_LIST_GONE(8258CC30, "AllocateResolve")
