// The session unit's hand ports (docs/multiplayer.md, "The netcode made native").
//
// The Xbox Live session's state machine over the network session
// ([0x82816E3C], schema Session; known-data.md): its create, join, start,
// end, leave and delete, the leaderboard reads and the stats upload, the
// manager's per-state handlers sub_82293358 picks by [0x826C6AA8], the debug
// displays sub_82292828 picks (their prints through the empty sub_82106540
// left out, as the other ports do), the leaderboard read's polls, a
// quaternion's rotation of a vector and the race's per-tick sync
// (sub_821743A8). Every Live, XNet and XUser call is made as the original
// makes it (through the dispatch table, by address): a later step answers
// them from our master server.

#pragma once

#include <cstdint>

namespace lifted {
struct Regs;
}

namespace network::session {

// The guest stack a port runs on: the stack pointer at its entry (its
// caller's frame) and r13, both passed on to the calls it makes.
struct Stack {
  uint32_t sp;
  uint64_t r13;
};

// Each returns what the original leaves in r3 (and f1 where named).

// sub_82291478 Session::CarProperty (probably).
uint32_t CarProperty();
// sub_82291520 Session::SetPlayer (probably).
uint64_t SetPlayer(const Stack& stack);
// sub_822916D0, sub_82291C48, sub_82291D28, sub_82291F20: the debug
// displays of the states 0, 4109, 4110 and 4111.
uint64_t DebugIdle(uint32_t session);
uint64_t DebugState4109(uint32_t session);
uint64_t DebugState4110(uint32_t session);
uint64_t DebugState4111(uint32_t session);
// sub_82292020 Session::PollLeaderboardRead (probably).
uint64_t PollLeaderboardRead(const Stack& stack, uint32_t session);
// sub_82291760 Session::OnState4113 (probably).
uint64_t OnState4113(const Stack& stack, uint32_t session);
// sub_822917B8 Session::Create (probably).
uint64_t Create(const Stack& stack, uint32_t session);
// sub_82291858 Session::Join (probably).
uint64_t Join(const Stack& stack, uint32_t session);
// sub_82291920 Session::Start (probably).
uint64_t Start(const Stack& stack, uint32_t session);
// sub_822919A0 Session::End (probably).
uint64_t End(const Stack& stack, uint32_t session);
// sub_82291A40 Session::Leave (probably).
uint64_t Leave(const Stack& stack, uint32_t session);
// sub_82291AD0 Session::Delete (probably).
uint64_t Delete(const Stack& stack, uint32_t session);
// sub_82291B50 Session::OnState4112 (probably).
uint64_t OnState4112(const Stack& stack, uint32_t session);
// sub_82292338 Session::UploadDone (probably).
uint64_t UploadDone(const Stack& stack, uint32_t object);
// sub_822923B8 Session::RequestDone (probably).
uint32_t RequestDone();
// sub_822923D8, sub_82292518 Session::ReadStats, ReadReplay (probably).
uint64_t ReadStats(const Stack& stack, uint32_t object, uint32_t user);
uint64_t ReadReplay(const Stack& stack, uint32_t object, uint32_t user);
// sub_82292768 Session::ShowGamerCard (probably).
uint64_t ShowGamerCard(const Stack& stack, uint32_t row, uint32_t lr);
// sub_82292828 Session::DebugDraw (probably).
uint64_t DebugDraw(const Stack& stack, uint32_t session);
// sub_82292938 Session::OnIdle (probably).
uint64_t OnIdle(const Stack& stack, uint32_t session);
// sub_822929E8 Session::OnState4110 (probably).
uint64_t OnState4110(const Stack& stack, uint32_t session);
// sub_82292A48 Session::ReadMemberStats (probably).
uint64_t ReadMemberStats(const Stack& stack, uint32_t session);
// sub_82292B28 Session::WriteStats (probably).
uint64_t WriteStats(const Stack& stack, uint32_t session, uint32_t first);
// sub_82292DB8 Session::EnumerateStats (probably).
uint64_t EnumerateStats(const Stack& stack, uint32_t session);
// sub_82292E98 Session::StepRace (probably).
uint64_t StepRace(const Stack& stack, uint32_t session);
// sub_82292FB0 Session::OnState4111 (probably).
uint64_t OnState4111(const Stack& stack, uint32_t session);
// sub_82293028 Session::Upload (probably).
uint64_t Upload(const Stack& stack, uint32_t session);
// sub_82293190 Session::StepEnd (probably).
uint64_t StepEnd(const Stack& stack, uint32_t session);
// sub_82293288 Session::OnState4109 (probably).
uint64_t OnState4109(const Stack& stack, uint32_t session);
// sub_82293358 Session::Update (probably).
uint64_t Update(const Stack& stack, uint32_t session);
// sub_82293CD8 Quaternion::Rotate (probably): f1 back.
double QuaternionRotate(uint32_t out, uint32_t quaternion, uint32_t vector);
// sub_82293F68, sub_82293FD0 Shape::ToWorld, Shape::Rotate (probably):
// r3 back (out) and f1.
struct Result {
  uint64_t r3;
  double f1;
};
Result ShapeToWorld(const Stack& stack, uint32_t out, uint32_t shape, uint32_t vector);
Result ShapeRotate(const Stack& stack, uint32_t out, uint32_t shape, uint32_t vector);
// sub_821743A8 RaceSync::Tick (probably): r3 the race world. Its entry is
// hooks/race_world.cpp's (the harness's stand-in first), which calls
// RaceSyncRegs in place of the lifted original.
uint64_t RaceSync(const Stack& stack, uint32_t race_world);
void RaceSyncRegs(lifted::Regs& ctx);

}  // namespace network::session
