// The AI drivers natively: adapters in front of src/ai_drivers/
// (docs/functions/ai-drivers.md). Each leaves r3 (and f1 where the original
// leaves a value there) as the original does; those returning nothing leave
// r3 as it came, as the originals do. Functions whose recompiled callers have
// all been made native have no adapters (the flag switches their callers):
// AiDriver::ClearOtherIndexes (sub_82144ED8) and AiPath::ClearCorners
// (sub_8213C720), from AiPath::Reset; AiDriver::SpeedOverDistance
// (sub_821450E0) and AiDriver::CornerFactor (sub_821453A0), from
// AiDriver::LimitSpeed; LimitSpeed (sub_82139248), from LimitSpeedBlend;
// AiSkill::Load (sub_8213F730), from AiDriver::SetSkill; AiSkill::SetSource
// (sub_8213F900), from AiDriver::SetParams; AiPathEntry::SetLaneOffset
// (sub_8213B390), from AiPath::NormalizeByLane; AiDriver::ClearOthers
// (sub_821459B0), from ResetOthers and ClearCarState; and
// AiDriver::PickTargetBehind (sub_821451B8), from UpdateState5; IsFree
// (sub_821464B8), from UpdateAgainstPlayer; ClearFollow (sub_82146508) and
// ClearCarState (sub_82146588), from ResetFollow; IsSettled (sub_82146408),
// from AiDrivers::AllSettled; AiSkill::Reset (sub_8213F698), from
// ResetToMode1, ResetToMode0, AiSkill::Clear, Load and SetSource; SetSkill
// (sub_821393D8), from StartRace; AiPath::SetMode (sub_8213D508), from
// ResetToMode1, ResetToMode0 and StartRace; and AiOther::UpdateFlags
// (sub_82145450), from AiOther::Update and Mirror; ResetFollow
// (sub_821467B8), AiPath::ResetFor (sub_8213E658) and ResetOthers
// (sub_82145A48), from AiDriver::Reset; SetFlag2 (sub_82138D20), from
// ResetToMode1, ResetToMode0, ResetControl and StartRace; ResetToMode1
// (sub_82139450), from ResetControl; AccumulateSteer (sub_82138F00), from
// UpdateSteerInput; ClearPlan (sub_82139820), from StartRace, SetState2or3,
// SetStateFromList, SetState4 and ClearAll; Restart (sub_821395D0), from
// ResetAll; AiCorner::Init (sub_8213C698) and JoinCornerPair (sub_8213DD40),
// from AddCornersAt; JoinCorners (sub_8213BCD0) and JoinCornersShort
// (sub_8213BF28), from JoinCornerPair; UpdateState2, 3, 4 and 5
// (sub_82145F48, sub_821460C8, sub_82146220, sub_82146388), from
// UpdateState; and PickTarget (sub_82145118), from UpdateState2, 3 and 4 and
// IsSettled; LimitByCurve (sub_821390D0), LimitSpeedBlend (sub_82139B40) and
// AiPath::ClearCornerKind (sub_8213C710), from LimitForCorner; UpdateState
// (sub_82139AC8) and LimitForCorner (sub_8213A620), from UpdateTargetSpeed;
// UpdateTargetSpeed (sub_8213AB98), from UpdateSpeed; AiPath::TargetPoint
// (sub_8213B4D8), from SteerToTarget; and ThrottleForSpeed (sub_82139168),
// EaseThrottleForSteer (sub_82139B98), EaseThrottleForSlide (sub_82139BE8)
// and AiPath::HasKind2Ahead (sub_8213C148), from UpdatePedals; AiDriver::InitPath
// (sub_8213AD48) and AiSkill::Clear (sub_8213F700), from AiDrivers::Create;
// AiPathEntry::Widen (sub_8213C3A8) and AiPath::KeepToCornerSide
// (sub_8213CA18), from SetRanges; AiPath::SharesSections (sub_8213C010), from
// AddCornersAt and DropOffRouteCorners; and ApplyCornerLine (sub_8213BB58),
// from ApplyCornerLines; AiPath::PreferredSections (sub_8213C358), from
// CompareBranches and NormalizeByBranch; SpreadOffset (sub_8213B890), from
// ClampOffset; and AiPathEntry::NarrowToOtherEx (sub_8213C4C0), from
// NarrowBehind; AiPathEntry::BlockLeft (sub_8213C5C8) and BlockRight
// (sub_8213C630), AiDriver::AdjustForOther (sub_821452A0), from AvoidOnLeft
// and AvoidOnRight; MeasureOthers (sub_8213B650), from AvoidOthers; and
// AvoidOnLeft (sub_8213CB30), AvoidOnRight (sub_8213CD50) and
// ChooseSideForOther (sub_8213D788), from AvoidOthers (and ChooseSideForOther);
// AiSkill::TriggerStarts (sub_8213F958) and TriggerEnds (sub_8213FB48), from
// AiSkill::Update; AiDriver::UpdateSteerInput (sub_8213AC70) and
// AiPath::IsSlow (sub_8213C0E8), from UpdateSteering (and SteerToTarget);
// and UpdateSteering (sub_8213AEF0), SteerToTarget (sub_82138D78),
// UpdateSpeed (sub_8213ACD0), UpdatePedals (sub_8213A428) and LimitThrottle
// (sub_82139CB0), from AiDriver::Drive; AiPath::ContinueLine (sub_8213DB08),
// from PlanCorners and PlanLine; and ApproachCorner (sub_8213DE30),
// CornerToEntry (sub_8213E018), CornerToApex (sub_8213E1D0) and CornerToExit
// (sub_8213E360), from PlanCorners (sub_8213E7B8), from PlanLine; and
// ClampOffset (sub_8213CF58), from FollowTargets, ContinueLine,
// ApproachCorner and the CornerTo steps; AiOther::UpdateTimer (sub_821456A0),
// Mirror (sub_82145610) and Update (sub_821454C8), from
// AiDriver::CompareWith (sub_82145B08), from AiDrivers::UpdateAll; and
// AiDriver::KeepsGapFrom (sub_82145048) and AiOther::PlanReaction
// (sub_821456F8), from AiDriver::ReactToOthers. Since the fifth migration:
// AiDriver::Update (sub_8213B310), from DriveCar; UpdateAgainstPlayer
// (sub_82146608) and UpdateHalfWidth (sub_82145230), from ReadVehicle;
// Angle::Wrap (sub_82145408), from SteerToTarget and ReadVehicle;
// ResetToMode0 (sub_821394F0), from UpdateIdle; SetState2or3 (sub_82139E40),
// from AiDrivers::StartGroup; SetStateFromList (sub_82139EA8) and SetState4
// (sub_82139FA0), from StartRanked; Drive (sub_8213B058), from
// AiDriver::Update; AiPath::Update (sub_8213F530), from UpdateIdle and
// AiDriver::Update; AiPath::Reset (sub_8213D438), from its native callers;
// CompareBranches (sub_8213C788), from FindSideSection and KeepBranch;
// BranchMasks (sub_8213E500), from KeepBranch and Extend; LeaderBranchKind
// (sub_8213D1F0), from StartGroup and StartRanked; RaceAllowsSides
// (sub_8213D318), from BranchMasks; FollowLeaderBranch (sub_8213EB48),
// DropPassed (sub_8213F2E0), Extend (sub_8213ECF8), RefreshPoints
// (sub_8213B5D8), SetRanges (sub_8213D670), FollowTargets (sub_8213D9D8),
// PlanLine (sub_8213F4B0), AiDriver::ReactToOthers (sub_82145CA8) and
// AvoidOthers (sub_8213E690), from AiPath::Update; LeftEntry (sub_8213F140),
// DropPassedSections (sub_8213BA48) and AdvanceCorners (sub_8213D020), from
// DropPassed; KeepBranch (sub_8213EAB0) and WithinRoadAt (sub_8213C1A0),
// from LeftEntry; and FindSideSection (sub_8213D550), NarrowToOther
// (sub_8213C420), NarrowBehind (sub_8213D140), AddCornersAt (sub_8213E970),
// DropOffRouteCorners (sub_8213DC08) and ApplyCornerLines (sub_8213CFC8), from
// Extend.

#include "guest.h"
#include "hooks/native_entry.h"
#include "lifted/originals.h"

#include "ai_drivers/ai_drivers.h"
#include "hooks/ai_drivers.h"
#include "hooks/guest_call.h"
#include "base/flags.h"
#include "lifted/sdk.h"

ITC_FLAG_BOOL(native_ai_drivers, true, "ITC",
              "Run the AI drivers (docs/functions/ai-drivers.md: AiDriver::InitPath "
              "sub_8213AD48, AiDriver::Of sub_82139728, CarInput::Clear sub_820C96E8, "
              "AiDriver::ClearFollow sub_82146508, AiDriver::ClearOtherIndexes sub_82144ED8, "
              "AiPath::ClearCorners sub_8213C720, AiPath::ClearCornerKind sub_8213C710, "
              "AiSkill::Reset sub_8213F698, Angle::Wrap sub_82145408, RaceTime::FromTicks "
              "sub_82101760, AiDriver::SetFlag2 sub_82138D20, AiDriver::IsFree sub_821464B8, "
              "AiDriver::SpeedOverDistance sub_821450E0, AiDriver::CornerFactor sub_821453A0, "
              "AiDriver::ReadCar sub_82144F50, AiDriver::UpdateHalfWidth sub_82145230, "
              "AiPath::TargetPoint sub_8213B4D8, AiSkill::Clear sub_8213F700, AiSkill::SetSource "
              "sub_8213F900, AiSkill::Load sub_8213F730, AiDriver::LimitSpeed sub_82139248, "
              "AiDriver::LimitByCurve sub_821390D0, AiDriver::EaseThrottleForSteer sub_82139B98, "
              "AiPath::HasKind2Ahead sub_8213C148, AiPath::IsSlow sub_8213C0E8, "
              "AiPath::PreferredSections sub_8213C358, AiPath::RaceAllowsSides sub_8213D318, "
              "AiPath::RefreshPoints sub_8213B5D8, AiPath::Reset sub_8213D438, "
              "AiPathEntry::SetLaneOffset sub_8213B390, AiOther::UpdateFlags sub_82145450, "
              "AiOther::UpdateTimer sub_821456A0, AiDriver::ClearOthers sub_821459B0, "
              "AiDriver::PickTarget sub_82145118, AiDriver::PickTargetBehind sub_821451B8, "
              "AiDriver::KeepsGapFrom sub_82145048, AiDriver::SetParams sub_82138D00, "
              "AiDriver::SetSkill sub_821393D8, AiDriver::ClearPlan sub_82139820, "
              "AiDriver::LimitSpeedBlend sub_82139B40, AiPath::SetMode sub_8213D508, "
              "AiPath::ResetFor sub_8213E658, AiPath::NormalizeByLane sub_8213B428, "
              "AiDriver::UpdateLane sub_82144EF8, AiDriver::ResetOthers sub_82145A48, "
              "AiDriver::ClearCarState sub_82146588, AiDriver::UpdateState4 sub_82146220, "
              "AiDriver::UpdateState5 sub_82146388, AiDriver::IsSettled sub_82146408, "
              "AiOther::Mirror sub_82145610, AiPathEntry::BlockLeft sub_8213C5C8, "
              "AiPathEntry::BlockRight sub_8213C630, AiCorner::Init sub_8213C698, "
              "AiPath::WithinRoadAt sub_8213C1A0, AiDriver::ResetToMode1 sub_82139450, "
              "AiDriver::ResetToMode0 sub_821394F0, AiDriver::StartRace sub_82139DA0, "
              "AiDriver::ResetFollow sub_821467B8, AiDrivers::AllSettled sub_8213ADF8, "
              "AiDriver::AccumulateSteer sub_82138F00, AiDriver::ThrottleForSpeed sub_82139168, "
              "AiDriver::EaseThrottleForSlide sub_82139BE8, AiDriver::LimitThrottle "
              "sub_82139CB0, AiDriver::AdjustForOther sub_821452A0, "
              "AiDriver::UpdateAgainstPlayer sub_82146608, AiOther::Update sub_821454C8, "
              "AiDriver::ResetControl sub_82139580, AiDriver::Reset sub_8213AAA8, "
              "AiDriver::UpdateSteerInput sub_8213AC70 (with its kinds 2 and 3's steps, "
              "sub_8213AB40, sub_82139A08, sub_8213A200, sub_82138FA8 and sub_821392D8, never "
              "seen in play), "
              "AiPath::DropPassedSections sub_8213BA48, AiPath::SharesSections sub_8213C010, "
              "AiPathEntry::Widen sub_8213C3A8, AiPathEntry::NarrowToOther sub_8213C420, "
              "AiPath::AdvanceCorners sub_8213D020, AiDriver::Restart sub_821395D0, "
              "AiDrivers::ResetAll sub_82139750, AiDriver::SetState2or3 sub_82139E40, "
              "AiDriver::SetStateFromList sub_82139EA8, AiDriver::SetState4 sub_82139FA0, "
              "AiDrivers::ClearAll sub_8213A140, AiPath::JoinCorners sub_8213BCD0, "
              "AiPath::JoinCornersShort sub_8213BF28, AiPath::JoinCornerPair sub_8213DD40 "
              "(with its equal directions' steps, JoinCornersByExit sub_8213BDF0 and "
              "JoinCornersByEntry sub_8213BE80, never seen in play), AiPath::AddCornersAt sub_8213E970, "
              "AiDriver::UpdateState2 sub_82145F48, AiDriver::UpdateState3 sub_821460C8, "
              "AiDriver::UpdateState sub_82139AC8 (with its state 6's step, sub_821462A0, never "
              "seen in play), AiDriver::LimitForCorner sub_8213A620, "
              "AiDriver::UpdateTargetSpeed sub_8213AB98, AiDriver::UpdateSpeed sub_8213ACD0, "
              "AiDriver::SteerToTarget sub_82138D78, AiDriver::UpdatePedals sub_8213A428, "
              "AiDrivers::Create sub_8213B1E0, AiDrivers::Destroy sub_8213B2B8 (AiDrivers::DestroyRings "
              "sub_8213AD98 with it), AiPath::ApplyCornerLine sub_8213BB58, "
              "AiPath::ApplyCornerLines sub_8213CFC8, AiPath::KeepToCornerSide sub_8213CA18, "
              "AiPath::SetRanges sub_8213D670, AiPath::DropOffRouteCorners sub_8213DC08, "
              "AiPath::SpreadOffset sub_8213B890, AiPath::ClampOffset sub_8213CF58, "
              "AiPathEntry::NarrowToOtherEx sub_8213C4C0, AiPath::NarrowBehind sub_8213D140, "
              "AiPath::CompareBranches sub_8213C788, AiPath::NormalizeByBranch sub_8213C908, "
              "AiPath::MeasureOthers sub_8213B650, AiPath::AvoidOnLeft sub_8213CB30, "
              "AiPath::AvoidOnRight sub_8213CD50, AiPath::ChooseSideForOther sub_8213D788, "
              "AiPath::AvoidOthers sub_8213E690 (with its flag 0x10's step, sub_8213D898, never "
              "seen in play), AiSkill::TriggerStarts sub_8213F958, AiSkill::TriggerEnds "
              "sub_8213FB48, AiSkill::Update sub_8213FCF8 (their conditions sub_8213F7E0 and "
              "sub_8213F868, and kind 0's steps sub_8213F9A4 and sub_8213FB98, never seen in "
              "play, ported with them), AiDriver::UpdateSteering sub_8213AEF0, AiDriver::Drive "
              "sub_8213B058, AiPath::ContinueLine sub_8213DB08, AiPath::ApproachCorner sub_8213DE30, "
              "AiPath::CornerToEntry sub_8213E018, AiPath::CornerToApex sub_8213E1D0, "
              "AiPath::CornerToExit sub_8213E360, AiPath::PlanCorners sub_8213E7B8, "
              "AiPath::PlanLine sub_8213F4B0, AiPath::BranchMasksFor sub_8213D378 (with its kinds 1, 6 "
              "and 7's step, sub_8213D3D8, never seen in play), AiPath::LeaderBranchKind "
              "sub_8213D1F0 (its kind 5's step sub_8213D2B8 with it), AiPath::FindSideSection "
              "sub_8213D550, AiPath::FollowTargets sub_8213D9D8, AiPath::FollowLeaderBranch "
              "sub_8213EB48 (its kind 5's step sub_8213EC8C with it), AiDriver::CompareWith "
              "sub_82145B08, AiDrivers::UpdateAll sub_82139628 (the drivers' updates, through "
              "their +6148, on the translated code), AiOther::PlanReaction sub_821456F8, "
              "AiDriver::ReactToOthers sub_82145CA8, AiDrivers::StartGroup sub_8213A000, "
              "AiDrivers::StartRanked sub_8213A8B0, AiDriver::ReadVehicle sub_821467F0, "
              "AiDriver::ReadVehicleOwnSlice sub_821469D0, AiPath::BranchMasks sub_8213E500, "
              "AiPath::KeepBranch sub_8213EAB0, AiPath::LeftEntry sub_8213F140, "
              "AiPath::DropPassed sub_8213F2E0, AiPath::Extend sub_8213ECF8 (the path's "
              "normalizer through its +5532 natively when it's NormalizeByLane or "
              "NormalizeByBranch, and AddCornersAt's join step on the translated code), "
              "AiPath::Update sub_8213F530, AiDriver::Update sub_8213B310, AiDriver::DriveCar "
              "sub_8215F678, AiDriver::UpdateIdle sub_821399A8) "
              "natively instead of "
              "through the translated code (the same words, bit for bit; checked by "
              "--run_harnesses=ai_drivers). Those "
              "reached only from native callers have no adapters, and the flag switches their "
              "callers: sub_8213AD98, sub_82144ED8, sub_8213C720, sub_821450E0, sub_821453A0, sub_82139248, "
              "sub_8213F730, sub_8213F900, sub_8213B390, sub_821459B0, sub_821451B8, sub_821464B8, "
              "sub_82146508, sub_82146588, sub_82146408, sub_8213F698, sub_821393D8, sub_8213D508, "
              "sub_82145450, sub_821467B8, sub_82138D20, sub_82139450, sub_82138F00, sub_8213E658, "
              "sub_82145A48, sub_82139820, sub_821395D0, sub_8213C698, sub_8213DD40, "
              "sub_8213BCD0, sub_8213BF28, sub_82145F48, sub_821460C8, sub_82146220, sub_82146388, "
              "sub_82145118, sub_821390D0, sub_82139B40, sub_8213C710, sub_82139AC8, sub_8213A620, "
              "sub_8213AB98, sub_8213B4D8, sub_82139168, sub_82139B98, sub_82139BE8, "
              "sub_8213C148, sub_8213AD48, sub_8213F700, sub_8213C3A8, sub_8213CA18, sub_8213C010, "
              "sub_8213BB58, sub_8213C358, sub_8213B890, sub_8213C4C0, sub_8213C5C8, sub_8213C630, "
              "sub_821452A0, sub_8213B650, sub_8213CB30, sub_8213CD50, sub_8213D788, sub_8213F958, "
              "sub_8213FB48, sub_8213AC70, sub_8213C0E8, sub_8213AEF0, sub_82138D78, sub_8213ACD0, "
              "sub_8213A428, sub_82139CB0, sub_8213DB08, sub_8213DE30, sub_8213E018, sub_8213E1D0, "
              "sub_8213E360, sub_8213E7B8, sub_8213CF58, sub_821456A0, sub_82145610, sub_821454C8, "
              "sub_82145B08, sub_82145048, sub_821456F8, sub_8213B310, sub_82146608, sub_82145230, "
              "sub_82145408, sub_821394F0, sub_82139E40, sub_82139EA8, sub_82139FA0, sub_8213B058, "
              "sub_8213F530, sub_8213D438, sub_8213C788, sub_8213E500, sub_8213D1F0, sub_8213D318, "
              "sub_8213EB48, sub_8213F2E0, sub_8213F140, sub_8213EAB0, sub_8213C1A0, sub_8213BA48, "
              "sub_8213ECF8, sub_8213D550, sub_8213C420, sub_8213D140, sub_8213B5D8, sub_8213D670, "
              "sub_8213D9D8, sub_8213F4B0, sub_8213E970, sub_8213DC08, sub_8213D020, sub_8213CFC8, "
              "sub_82145CA8, sub_8213E690");

// Defines an adapter: `body` uses `ctx`.
#define ITC_AI_DRIVERS(address, body)   \
  ITC_NATIVE_ENTRY(address, ITC_FLAG(native_ai_drivers)) { \
    ctx.fpscr.disableFlushMode();       \
    body;                               \
  }

using namespace ai_drivers;

hooks::AiStandIn hooks::g_drive_car_stand_in = nullptr;
hooks::AiStandIn hooks::g_update_idle_stand_in = nullptr;
hooks::AiStandIn hooks::g_update_all_stand_in = nullptr;

// --- Set-up and clears (r3 kept) ---

ITC_AI_DRIVERS(82139728, ctx.r3.u64 = Of(ctx.r3.u32))
ITC_AI_DRIVERS(820C96E8, ClearCarInput(ctx.r3.u32))

// --- Small reads and steps ---

ITC_AI_DRIVERS(82101760, ctx.r3.u64 = TimeFromTicks(ctx.r3.u32))
ITC_AI_DRIVERS(82144F50, ctx.r3.u64 = ReadCar(ctx.r3.u32))

// --- Set-up, modes and the plan ---

// AiDriver::SetParams (sub_82138D00), StartRace (sub_82139DA0) and
// ResetControl (sub_82139580) have no adapters: their only callers in play,
// AiDriver::Setup (racer controllers) and the native drivers' functions,
// call their plain C++.
// The path's +5532 in mode 1 (no direct callers): r3 not read, r4 = the
// entry, r5 = the position, r6 = &the lane, r7 = the masks or 0.
ITC_AI_DRIVERS(8213B428, ctx.r3.u64 = NormalizeByLane(ctx.r4.u32, ctx.r5.u32, ctx.r6.u32,
                                                      ctx.r7.u32))
// The original's frame 128 bytes down; r3 left at its clamped position
// (ClampPosition's out), as the original leaves it.
ITC_AI_DRIVERS(82144EF8, UpdateLane(ctx.r3.u32, ctx.r1.u32 - 128);
               ctx.r3.u64 = ctx.r1.u32 - 128 + 80)

// --- Starts and resets ---

// The copies in the original's frame (6,320 bytes down); the original where
// one can't be made natively.
ITC_NATIVE_ENTRY_ALWAYS(8213ADF8) {
  
  if (ITC_FLAG(native_ai_drivers)) {
    ctx.fpscr.disableFlushMode();
    uint32_t result = 0;
    if (AllSettled(ctx.r1.u32 - 6320, &result)) {
      ctx.r3.u64 = result;
      return;
    }
  }
  lifted::original::c8213ADF8(ctx);
}

// --- Resets, steering input and the path's lists ---

ITC_AI_DRIVERS(8213AAA8, ctx.r3.u64 = ResetDriver(ctx.r3.u32))

// --- The states and the drivers' resets (the originals' frames: 112 or 128
// bytes down) ---

ITC_AI_DRIVERS(82139750, ctx.r3.u64 = ResetAll(ctx.r1.u32 - 128))
ITC_AI_DRIVERS(8213A140, ctx.r3.u64 = ClearAll(ctx.r1.u32 - 128))


// --- The drivers' table and the path's lines and ranges ---

// The original where operator new fails natively.
ITC_NATIVE_ENTRY_ALWAYS(8213B1E0) {
  
  if (ITC_FLAG(native_ai_drivers)) {
    ctx.fpscr.disableFlushMode();
    uint64_t r3 = 0;
    if (Create(&r3)) {
      ctx.r3.u64 = r3;
      return;
    }
  }
  lifted::original::c8213B1E0(ctx);
}

// The original where the table can't be freed natively.
ITC_NATIVE_ENTRY_ALWAYS(8213B2B8) {
  
  if (ITC_FLAG(native_ai_drivers)) {
    uint64_t r3 = ctx.r3.u64;
    if (Destroy(&r3)) {
      ctx.r3.u64 = r3;
      return;
    }
  }
  lifted::original::c8213B2B8(ctx);
}

// --- The path's offsets, narrowing and branches ---

// The path's +5532 in mode 0 (no direct callers): r4 = the entry, r5 = the
// position, r6 = &the lane, r7 = the masks or 0.
ITC_AI_DRIVERS(8213C908, ctx.r3.u64 = NormalizeByBranch(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32,
                                                        ctx.r6.u32, ctx.r7.u32))

// --- The skill's timed triggers (f1 the last trigger's value of kinds 6 and
// 7, as the original leaves it) ---

// r3 = the skill, r4 = its driver.
ITC_AI_DRIVERS(8213FCF8, {
  double f1 = 0;
  bool f1_set = false;
  ctx.r3.u64 = UpdateSkill(ctx.r3.u32, ctx.r4.u32, &f1, &f1_set);
  if (f1_set) {
    ctx.f1.f64 = f1;
  }
})

// --- The path's branch kinds and lines ---

// r3 = &the kind; the list's address sign-extended, as the original's lis
// leaves it.
ITC_AI_DRIVERS(8213D378, ctx.r3.s64 = int32_t(BranchMasksFor(ctx.r3.u32)))

// --- The drivers' updates and the pairs ---

namespace {
struct UpdateCall {
  lifted::Regs* ctx;
};
// A driver's update (its +6148), called from a frame like UpdateAll's (176
// bytes, returning to 0x82139684) with r3 = the driver, as the original.
uint64_t CallDriverUpdate(void* user, uint64_t driver, uint32_t function) {
  auto& call = *static_cast<UpdateCall*>(user);
  lifted::Regs& ctx = *call.ctx;
  // The two updates the game sets (UpdateStarting, then UpdateTrack) are
  // plain C++: called straight, with the registers the call by address
  // leaves (the frame's back chain, lr, ctr, r3 and f1).
  if (function == kUpdateTrack || function == kUpdateStarting) {
    const uint32_t frame = ctx.r1.u32 - 176;
    guest::StoreU32(frame, ctx.r1.u32);
    ctx.lr = 0x82139684;
    ctx.ctr.u64 = function;
    double f1 = ctx.f1.f64;
    ctx.r3.u64 = function == kUpdateTrack
                     ? UpdateTrack(uint32_t(driver), frame, ctx.r13.u64, &f1)
                     : UpdateStarting(uint32_t(driver), frame, ctx.r13.u64, &f1);
    ctx.f1.f64 = f1;
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u64;
  }
  guest_call::InFrame(ctx, 176, 0x82139684, [&](uint32_t) {
    ctx.r3.u64 = driver;
    lifted::CallFromContext(ctx, function);
  });
  ctx.fpscr.disableFlushMode();
  return ctx.r3.u64;
}
}  // namespace

// The updates are recompiled code (through the driver's +6148); the
// original's frame 176 bytes down.
void hooks::AiUpdateAll(lifted::Regs& ctx) {
  if (g_update_all_stand_in != nullptr) {
    lifted::Sdk(ctx, g_update_all_stand_in);
    return;
  }
  if (!ITC_FLAG(native_ai_drivers)) {
    lifted::original::c82139628(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  UpdateCall call;
  call.ctx = &ctx;
  ctx.r3.u64 = UpdateAll(ctx.r1.u32 - 176, CallDriverUpdate, &call);
}
ITC_NATIVE_ENTRY_ALWAYS(82139628) {
  
  hooks::AiUpdateAll(ctx);
}

// --- The drivers' starts (the originals' frames: 160 and 224 bytes down) ---

ITC_AI_DRIVERS(8213A000, ctx.r3.u64 = StartGroup(ctx.r1.u32 - 160))
ITC_AI_DRIVERS(8213A8B0, ctx.r3.u64 = StartRanked(ctx.r1.u32 - 224))

// --- Reading the vehicle (r3 UpdateAgainstPlayer's, as the originals leave
// it) ---

// r4 = the slice record or 0.
ITC_AI_DRIVERS(821467F0, ctx.r3.u64 = ReadVehicle(ctx.r3.u32, ctx.r4.u32))
ITC_AI_DRIVERS(821469D0, ctx.r3.u64 = ReadVehicleOwnSlice(ctx.r3.u32))

// --- The path's update ---

namespace {
struct PathCall {
  lifted::Regs* ctx;
};
// The path's normalizer when it's neither of the native ones (never in the
// game: AiPath::SetMode sets only those), called from Extend's frame (its
// back chain written, returning to 0x8213EEDC) as the original calls it.
uint64_t CallNormalizer(void* user, uint32_t function, uint32_t frame, uint32_t path,
                        uint32_t entry, uint32_t position, uint32_t lane, uint64_t masks) {
  auto& call = *static_cast<PathCall*>(user);
  lifted::Regs& ctx = *call.ctx;
  const uint64_t saved = ctx.r1.u64;
  guest::StoreU32(frame, frame + 208);
  ctx.r1.u64 = frame;
  ctx.lr = 0x8213EEDC;
  ctx.r3.u64 = path;
  ctx.r4.u64 = entry;
  ctx.r5.u64 = position;
  ctx.r6.u64 = lane;
  ctx.r7.u64 = masks;
  lifted::CallFromContext(ctx, function);
  ctx.r1.u64 = saved;
  ctx.fpscr.disableFlushMode();
  return ctx.r3.u64;
}
}  // namespace

// --- The drivers' updates (f1 Drive's, as the originals leave it) ---

// r3 = the car's input record (left in r3), r4 = the racer's index, r5 = the
// flag; the original's frame 144 bytes down.
void hooks::AiDriveCar(lifted::Regs& ctx) {
  if (g_drive_car_stand_in != nullptr) {
    lifted::Sdk(ctx, g_drive_car_stand_in);
    return;
  }
  if (ITC_FLAG(native_ai_drivers)) {
    ctx.fpscr.disableFlushMode();
    PathCall call{&ctx};
    const PathCalls calls{&call, CallNormalizer};
    uint64_t r3 = 0;
    double f1 = 0;
    const uint64_t input = ctx.r3.u64;
    if (DriveCar(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32 - 144, calls, &r3, &f1)) {
      ctx.r3.u64 = input;
      ctx.f1.f64 = f1;
      return;
    }
  }
  lifted::original::c8215F678(ctx);
}
ITC_NATIVE_ENTRY_ALWAYS(8215F678) {
  
  hooks::AiDriveCar(ctx);
}
// The original's frame 96 bytes down.
void hooks::AiUpdateIdle(lifted::Regs& ctx) {
  if (g_update_idle_stand_in != nullptr) {
    lifted::Sdk(ctx, g_update_idle_stand_in);
    return;
  }
  if (ITC_FLAG(native_ai_drivers)) {
    ctx.fpscr.disableFlushMode();
    PathCall call{&ctx};
    const PathCalls calls{&call, CallNormalizer};
    bool done = false;
    const uint64_t r3 = UpdateIdle(ctx.r3.u32, ctx.r1.u32 - 96, calls, &done);
    if (done) {
      ctx.r3.u64 = r3;
      return;
    }
  }
  lifted::original::c821399A8(ctx);
}
ITC_NATIVE_ENTRY_ALWAYS(821399A8) {
  
  hooks::AiUpdateIdle(ctx);
}

// --- The corners' steps with no recompiled callers left (never seen in
// play; their native callers call the plain C++) ---

// AiDriver::SteerIntoCorner: r3 = the driver, r4 = the corner record; the
// original's frame 96 bytes down; f1 as the original leaves it.
ITC_AI_DRIVERS(8213AB40, {
  double f1 = 0;
  bool f1_set = false;
  ctx.r3.u64 = SteerIntoCorner(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 96, &f1, &f1_set);
  if (f1_set) {
    ctx.f1.f64 = f1;
  }
})
// AiPath::JoinCornersByExit (r3 kept) and JoinCornersByEntry: r4 = a, r5 = b,
// r6 = &the overlap.
ITC_AI_DRIVERS(8213BDF0, JoinCornersByExit(ctx.r4.u32, ctx.r5.u32, ctx.r6.u32))
ITC_AI_DRIVERS(8213BE80, ctx.r3.u64 = JoinCornersByEntry(ctx.r4.u32, ctx.r5.u32, ctx.r6.u32))

// The other steps whose lifted copies are retired (wave B of
// docs/hot-path-host-order.md): their lifted callers call these entries.

// AiDriver::LimitSlide: r3 = the driver (kept), r4 = the corner record,
// r5 = &the flag.
ITC_AI_DRIVERS(821392D8, LimitSlide(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32))
// AiDriver::SteerByRoom: r3 = the driver, r4 = the corner record, r5 = &the
// room (out).
ITC_AI_DRIVERS(82138FA8, ctx.r3.u64 = SteerByRoom(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32))
// AiDriver::SteerOutOfCorner: r3 = the driver, r4 = the corner record; the
// original's frame 96 bytes down.
ITC_AI_DRIVERS(82139A08,
               ctx.r3.u64 = SteerOutOfCorner(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 96))
// AiDriver::SteerAtCornerPoint: r3 = the driver, r4 = the corner record,
// r5 = &the ring index; the original's frame 128 bytes down; f1 as the
// original leaves it.
ITC_AI_DRIVERS(8213A200, {
  double f1 = 0;
  bool f1_set = false;
  ctx.r3.u64 = SteerAtCornerPoint(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32 - 128, &f1,
                                  &f1_set);
  if (f1_set) {
    ctx.f1.f64 = f1;
  }
})
// AiPath::AvoidByLane: r3 = the path, r4 = a MeasureOthers record, r5 = the
// driver's record of that racer; the original's frame 96 bytes down.
ITC_AI_DRIVERS(8213D898,
               ctx.r3.u64 = AvoidByLane(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32 - 96))
// AiSkill's conditions: r3 = the driver; EntryWord's in r3, EntryValue's in
// f1 (r3 kept).
ITC_AI_DRIVERS(8213F7E0, ctx.r3.u64 = SkillEntryWord(ctx.r3.u32))
ITC_AI_DRIVERS(8213F868, ctx.f1.f64 = SkillEntryValue(ctx.r3.u32))
// AiDriver::UpdateState6: r3 = the driver, r4 = &the target speed.
ITC_AI_DRIVERS(821462A0, ctx.r3.u64 = UpdateState6(ctx.r3.u32, ctx.r4.u32))
// The drivers' two updates (their +6148): r3 = the driver, r1 the caller's
// stack pointer. UpdateTrack's f1 starts at 0 (the lifted body takes none);
// UpdateStarting's is the caller's when ReadCar returns 0.
ITC_AI_DRIVERS(821398C0, {
  double f1 = 0;
  ctx.r3.u64 = UpdateTrack(ctx.r3.u32, ctx.r1.u32, ctx.r13.u64, &f1);
  ctx.f1.f64 = f1;
})
ITC_AI_DRIVERS(8213A1B8, {
  double f1 = ctx.f1.f64;
  ctx.r3.u64 = UpdateStarting(ctx.r3.u32, ctx.r1.u32, ctx.r13.u64, &f1);
  ctx.f1.f64 = f1;
})
// AiPath::NoteFixedSections: r3 = the path.
ITC_AI_DRIVERS(8213C248, ctx.r3.u64 = NoteFixedSections(ctx.r3.u32, ctx.r1.u32))

// --- For the fallback originals (docs/missing-functions.md) ---

// Ports with no adapter that lifted/originals.cpp calls by address. `frame`
// is the original's own frame (its size below the caller's stack pointer,
// r1 at entry); the void ones leave r3 as it came, as the others here.
#define ITC_AI_DRIVERS_DIRECT(address, ...) \
  ITC_DIRECT_ENTRY(address) {               \
    ctx.fpscr.disableFlushMode();           \
    __VA_ARGS__;                            \
  }

// r3 = the driver, r4 = &the word.
ITC_AI_DRIVERS_DIRECT(82138D20, ctx.r3.u64 = SetFlag2(ctx.r3.u32, ctx.r4.u32))
ITC_AI_DRIVERS_DIRECT(82139580, ResetControl(ctx.r3.u32, ctx.r1.u32 - 112))
ITC_AI_DRIVERS_DIRECT(82139DA0, ctx.r3.u64 = StartRace(ctx.r3.u32, ctx.r1.u32 - 112))
// r3 = the driver, r4 = the car's input record; f1 as the original leaves it.
ITC_AI_DRIVERS_DIRECT(8213B058, {
  double f1 = 0;
  ctx.r3.u64 = Drive(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 160, &f1);
  ctx.f1.f64 = f1;
})
ITC_AI_DRIVERS_DIRECT(8213B5D8, RefreshPoints(ctx.r3.u32))
// r3 = the entry, r4 = &at, r5 = &the width, r6 = &out.
ITC_AI_DRIVERS_DIRECT(8213C5C8, BlockLeft(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32))
ITC_AI_DRIVERS_DIRECT(8213C630, BlockRight(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32))
// r3 = the path, r4 = &the mode.
ITC_AI_DRIVERS_DIRECT(8213D508, ctx.r3.u64 = SetMode(ctx.r3.u32, ctx.r4.u32))
// r3 = the path, r4 = &the count.
ITC_AI_DRIVERS_DIRECT(8213D670, ctx.r3.u64 = SetRanges(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 128))
ITC_AI_DRIVERS_DIRECT(8213D9D8, FollowTargets(ctx.r3.u32, ctx.r1.u32 - 128))
ITC_AI_DRIVERS_DIRECT(8213E690, ctx.r3.u64 = AvoidOthers(ctx.r3.u32, ctx.r1.u32 - 272))
ITC_AI_DRIVERS_DIRECT(8213EB48, ctx.r3.u64 = FollowLeaderBranch(ctx.r3.u32))
// r3 = the path, r4 = the point; the normalizer as AiDriveCar's.
ITC_AI_DRIVERS_DIRECT(8213ECF8, {
  PathCall call{&ctx};
  const PathCalls calls{&call, CallNormalizer};
  ctx.r3.u64 = Extend(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 208, calls);
})
// r3 = the path, r4 = the point; the original where AdvanceCorners' copies
// can't be native.
ITC_AI_DRIVERS_DIRECT(8213F2E0, {
  uint64_t r3 = 0;
  if (DropPassed(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 160, &r3)) {
    ctx.r3.u64 = r3;
    return;
  }
  lifted::original::c8213F2E0(ctx);
})
ITC_AI_DRIVERS_DIRECT(8213F4B0, ctx.r3.u64 = PlanLine(ctx.r3.u32, ctx.r1.u32 - 96))
ITC_AI_DRIVERS_DIRECT(8213F698, ResetSkill(ctx.r3.u32))
ITC_AI_DRIVERS_DIRECT(82145118, PickTarget(ctx.r3.u32))
// r3 = the driver, r4 = the other's record, r5 = &the mode.
ITC_AI_DRIVERS_DIRECT(821452A0, AdjustForOther(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32))
// r3 = the record, r4 = &the gap, r5 = &the length.
ITC_AI_DRIVERS_DIRECT(821454C8, UpdateOther(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32))
// r3 = out, r4 = the record, r5 = &the value.
ITC_AI_DRIVERS_DIRECT(82145610, MirrorOther(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32))
// r3 = the record, r4 = &the index word, r5 = &the limit.
ITC_AI_DRIVERS_DIRECT(821456A0, UpdateOtherTimer(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32))
// r3 = the driver, r4 = &the count.
ITC_AI_DRIVERS_DIRECT(82145CA8, ctx.r3.u64 = ReactToOthers(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 240))

// For the fallback originals (docs/missing-functions.md): the ports the
// lift.py batches call by address. r3 = the driver (AccumulateSteer,
// PickTargetBehind) or &the angle (WrapAngle).
ITC_AI_DRIVERS_DIRECT(82138F00, AccumulateSteer(ctx.r3.u32))
ITC_AI_DRIVERS_DIRECT(821451B8, PickTargetBehind(ctx.r3.u32))
ITC_AI_DRIVERS_DIRECT(82145408, WrapAngle(ctx.r3.u32))
// r3 = the path, r4 = a MeasureOthers record, r5 = the driver's record of
// that racer; the original's frame 176 (left) or 160 (right) bytes down.
ITC_AI_DRIVERS_DIRECT(8213CB30,
                      ctx.r3.u64 = AvoidOnLeft(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32 - 176))
ITC_AI_DRIVERS_DIRECT(8213CD50,
                      ctx.r3.u64 = AvoidOnRight(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32 - 160))

// For the fallback originals (docs/missing-functions.md).
// r3 = the driver, kept.
ITC_AI_DRIVERS_DIRECT(8213AD48, InitPath(ctx.r3.u32))
// r3 = the skill, kept.
ITC_AI_DRIVERS_DIRECT(8213F700, ClearSkill(ctx.r3.u32))
ITC_AI_DRIVERS_DIRECT(82146408, ctx.r3.u64 = IsSettled(ctx.r3.u32))
// r3 left at the skill (+6048), as the original's tail call leaves it.
ITC_AI_DRIVERS_DIRECT(821394F0, ResetToMode0(ctx.r3.u32, ctx.r1.u32 - 128);
                      ctx.r3.u64 += 6048)
ITC_AI_DRIVERS_DIRECT(8213AD98, ctx.r3.u64 = DestroyRings(ctx.r3.u64))
// r3 = a, r4 = the other's index's address.
ITC_AI_DRIVERS_DIRECT(82145B08,
                      ctx.r3.u64 = CompareWith(ctx.r3.u64, ctx.r4.u32, ctx.r1.u32 - 144))
// AiPath::Update: r3 = the path. The original where DropPassed can't be
// native.
ITC_AI_DRIVERS_DIRECT(8213F530, {
  PathCall call{&ctx};
  const PathCalls calls{&call, CallNormalizer};
  uint64_t r3 = 0;
  if (UpdatePath(ctx.r3.u32, ctx.r1.u32 - 144, calls, &r3)) {
    ctx.r3.u64 = r3;
    return;
  }
  lifted::original::c8213F530(ctx);
})
// AiDriver::Update: r3 = the driver, r4 = the input record, r5 = &the flag;
// r3 and f1 Drive's. The original where AiPath::Update can't be native.
ITC_AI_DRIVERS_DIRECT(8213B310, {
  PathCall call{&ctx};
  const PathCalls calls{&call, CallNormalizer};
  uint64_t r3 = 0;
  double f1 = ctx.f1.f64;
  if (UpdateDriver(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32 - 112, calls, &r3, &f1)) {
    ctx.r3.u64 = r3;
    ctx.f1.f64 = f1;
    return;
  }
  lifted::original::c8213B310(ctx);
})
