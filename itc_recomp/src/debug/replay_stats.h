// Diagnostics (--log_replay_commands): how often the render thread replays
// each render command (the table at 0x8265EDE0; see docs/gpu-functions.md),
// with sample arguments for the commands not identified yet.

#pragma once

#include <cstdint>

namespace debug {

// Render thread, before a command handler runs: r3 = payload, r4 = arg1,
// r5 = arg2.
void ReplayStats_OnCommand(uint32_t id, uint32_t payload, uint32_t arg1,
                           uint32_t arg2);

// Render thread, after each frame's replay. Logs every 2 s.
void ReplayStats_OnFrame();

// --log_recorded_commands=N (docs/shader-rework-step5-frame.md): the
// commands the game recorded into the command list, counted as the replay
// meets them, by command id (the 0x44 markers aside), logged every N
// frames with the queue's bucket and key of the chunks that held them.
// Render thread: the chunk about to run (its bucket and key in the render
// queue), and each single command's id (the chunk kind 0's).
void RecordedCommands_OnChunk(uint32_t bucket, double key);
void RecordedCommands_OnSingle(uint32_t id);
bool RecordedCommands_On();

}  // namespace debug
