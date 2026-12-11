// The type12-5 unit's hand ports (docs/multiplayer.md, "The netcode made native").
//
// The type 12 mode's dialogs 11, 12 and 13 (their pages, steps and
// transitions), the +32 slot Interrupt, the time attack's course screen
// (NetTaCourse, machine 5) and the ranking screen's first handlers
// (docs/functions/network-mode.md). Each takes the stack pointer and r13 it
// was called with (`sp`, `r13`: its callees' frames go below its own) and
// its typed arguments; the guest calls go through the dispatch table.

#pragma once

#include <cstdint>

namespace network_mode::screens5 {

// The stack a port was called on: its callees get frames below `sp`.
struct Stack {
  uint32_t sp;
  uint32_t r13;
};

// sub_82277928 Type12Dialog11::Pages
uint64_t Dialog11Pages(Stack stack, uint32_t machine, uint32_t dispatcher);
// sub_82277950 Type12Dialog11::Update
uint64_t Dialog11Update(Stack stack, uint32_t machine);
// sub_82277A58 Type12Dialog11::Enter
uint64_t Dialog11Enter(Stack stack, uint32_t machine);
// sub_822785E0 ModeType12::Interrupt
uint32_t ModeType12Interrupt(Stack stack, uint32_t mode32, uint32_t reason);
// sub_8227E088 Type12Dialog13::Open
void Dialog13Open(uint32_t machine);
// sub_8227E0D8 Type12Dialog13::OnMessage33
uint64_t Dialog13OnMessage33(Stack stack);
// sub_8227E1D8 Type12Dialog13::OnMessage37
void Dialog13OnMessage37(uint32_t machine, uint32_t dispatcher);
// sub_8227E248 Type12Dialog13::Page0
uint64_t Dialog13Page0(Stack stack, uint32_t machine, uint32_t dispatcher);
// sub_8227E448 Type12Dialog13::Page1
uint32_t Dialog13Page1(uint32_t dispatcher);
// sub_8227E4F0 Type12Dialog13::Step0
uint32_t Dialog13Step0(Stack stack, uint32_t started);
// sub_8227E688 Type12Dialog13::Step1
uint32_t Dialog13Step1(Stack stack, uint32_t started);
// sub_8227E738 Type12Dialog13::Step2
uint32_t Dialog13Step2(Stack stack, uint32_t started);
// sub_8227E7C8 Type12Dialog13::Closed
uint32_t Dialog13Closed(Stack stack, uint32_t machine);
// sub_8227E830 Type12Dialog13::Pages
uint64_t Dialog13Pages(Stack stack, uint32_t machine, uint32_t dispatcher);
// sub_8227E858 Type12Dialog13::Update
uint64_t Dialog13Update(Stack stack, uint32_t machine);
// sub_8227E970 Type12Dialog13::Enter
uint64_t Dialog13Enter(Stack stack, uint32_t machine);
// sub_8227ECF8 Type12Dialog12::Page3
uint64_t Dialog12Page3(Stack stack, uint32_t machine);
// sub_8227EF18 Type12Dialog12::Open
void Dialog12Open(uint32_t machine);
// sub_8227EF68 Type12Dialog12::OnMessage32
uint64_t Dialog12OnMessage32(Stack stack);
// sub_8227EFA8 Type12Dialog12::OnMessage42
void Dialog12OnMessage42(uint32_t machine, uint32_t dispatcher);
// sub_8227F0F8 Type12Dialog12::OnMessage37
void Dialog12OnMessage37(uint32_t machine, uint32_t dispatcher);
// sub_8227F150 Type12Dialog12::Page0
uint64_t Dialog12Page0(Stack stack, uint32_t machine, uint32_t dispatcher);
// sub_8227F238 Type12Dialog12::Page1
uint32_t Dialog12Page1(uint32_t dispatcher);
// sub_8227F2E0 Type12Dialog12::Step0
uint32_t Dialog12Step0(Stack stack, uint32_t machine, uint32_t started);
// sub_8227F400 Type12Dialog12::Step1
uint32_t Dialog12Step1(Stack stack, uint32_t machine, uint32_t started);
// sub_8227F480 Type12Dialog12::Closed
uint32_t Dialog12Closed(Stack stack, uint32_t machine);
// sub_8227F4E8 Type12Dialog12::Pages
uint64_t Dialog12Pages(Stack stack, uint32_t machine, uint32_t dispatcher);
// sub_8227F518 Type12Dialog12::Update
uint64_t Dialog12Update(Stack stack, uint32_t machine);
// sub_8227F618 Type12Dialog12::Enter
uint64_t Dialog12Enter(Stack stack, uint32_t machine);
// sub_8227F9D8 NetTaCourse::SetLeaderboardView
void TaCourseSetLeaderboardView(uint32_t course, uint32_t kind);
// sub_8227FB08 NetTaCourse::OnMessage39
uint32_t TaCourseOnMessage39(Stack stack);
// sub_8227FB78 NetTaCourse::OnMessage40
uint32_t TaCourseOnMessage40(Stack stack);
// sub_8227FBE8 NetTaCourse::OnMessage41
void TaCourseOnMessage41();
// sub_8227FC08 NetTaCourse::OnMessage38
void TaCourseOnMessage38();
// sub_8227FC80 NetTaCourse::Horizontal
int32_t TaCourseHorizontal(Stack stack, uint32_t menu);
// sub_8227FFC8 NetTaCourse::Open
void TaCourseOpen(uint32_t machine);
// sub_82280058 NetTaCourse::OnMessage25
uint64_t TaCourseOnMessage25(Stack stack, uint32_t machine);
// sub_822800C0 NetTaCourse::Leave
uint64_t TaCourseLeave(Stack stack, uint32_t machine, uint32_t dispatcher);
// sub_822802C8 NetTaCourse::Page0
uint64_t TaCoursePage0(Stack stack, uint32_t dispatcher);
// sub_82280518 NetTaCourse::Page3
void TaCoursePage3(uint32_t dispatcher);
// sub_82280568 NetTaCourse::FadeOutStep
uint32_t TaCourseFadeOutStep(Stack stack, uint32_t started);
// sub_82280618 NetTaCourse::CursorStep
uint32_t TaCourseCursorStep(Stack stack, uint32_t started);
// sub_822806B8 NetTaCourse::ShowKind
uint64_t TaCourseShowKind(Stack stack);
// sub_82280798 NetTaCourse::ShowSetting
uint32_t TaCourseShowSetting(Stack stack);
// sub_82280840 NetTaCourse::ShowCourse
uint64_t TaCourseShowCourse(Stack stack);
// sub_82280AD8 NetTaCourse::SetScrollBar
uint32_t TaCourseSetScrollBar(Stack stack, uint32_t value);
// sub_82280B48 NetTaCourse::SetHelp
uint64_t TaCourseSetHelp(Stack stack, uint32_t text);
// sub_82280BC8 NetTaCourse::ShowArrows
uint32_t TaCourseShowArrows(Stack stack, uint32_t scroll);
// sub_82280C68 NetTaCourse::Pages
uint64_t TaCoursePages(Stack stack, uint32_t machine, uint32_t dispatcher);
// sub_82280CF0 NetTaCourse::SetUp
uint64_t TaCourseSetUp(Stack stack);
// sub_82281068 NetTaCourse::Intro
uint32_t TaCourseIntro(Stack stack, uint32_t started);
// sub_822812E0 NetTaCourse::KindStep
uint32_t TaCourseKindStep(Stack stack, uint32_t started);
// sub_82281358 NetTaCourse::SettingStep
uint32_t TaCourseSettingStep(Stack stack, uint32_t started);
// sub_822813D0 NetTaCourse::ScrollStep
uint32_t TaCourseScrollStep(Stack stack, uint32_t started);
// sub_82281648 NetTaCourse::Update
uint64_t TaCourseUpdate(Stack stack);
// sub_82281800 NetTaCourse::Enter
uint64_t TaCourseEnter(Stack stack);
// sub_822820A8 NetRanking::OnMessage39
void RankingOnMessage39();
// sub_822820F8 NetRanking::OnMessage40
void RankingOnMessage40();
// sub_82282138 NetRanking::Print
uint64_t RankingPrint(Stack stack, uint32_t lr);
// sub_82282150 NetRanking::TimeOf
void RankingTimeOf(uint32_t index, uint32_t out);
// sub_822821D8 NetRanking::ReadCounts
uint64_t RankingReadCounts(Stack stack);
// sub_822822C0 NetRanking::ScrollTo
uint32_t RankingScrollTo(uint32_t data_address, uint32_t rank);
// sub_82282630 NetRanking::Open
uint64_t RankingOpen(Stack stack, uint32_t machine);

}  // namespace network_mode::screens5
