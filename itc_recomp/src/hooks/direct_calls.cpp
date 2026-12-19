// Hand ports called straight from a caller's registers (lifted::TryDirect,
// src/lifted/regs.h): the hottest calls by address on the logic thread,
// whose targets are hand ports with entries of their own. Each case runs
// what its entry runs, with the same flags, and leaves r3 and f1 as the
// entry leaves them; a case it can't answer the same way returns false and
// the call goes through the dispatch table as before.

#include "lifted/regs.h"
#include "lifted/originals.h"

#include "action_mappers/action_mappers.h"
#include "base/flags.h"
#include "debug/pause_menu_log.h"
#include "frame_pacing/game_messages.h"
#include "framework/framework.h"
#include "hooks/draw_order.h"
#include "input/input_manager.h"
#include "race_states/race_states.h"
#include "schema/input.h"

ITC_FLAG_DECLARE(bool, native_input);
ITC_FLAG_DECLARE(bool, native_vehicle_accessors);
ITC_FLAG_DECLARE(bool, native_framework);
ITC_FLAG_DECLARE(bool, native_action_mappers);

namespace {

// RenderQueue::Add (sub_8258EDC8, the queue's slot 4), as its entry
// (src/hooks/draw_order.cpp): draws::DrawOrder::Add.
bool DrawOrderAdd(lifted::Regs& regs) {
  lifted::ScalarFloatMode();
  regs.r3.u64 = hooks::DrawOrderAdd(regs.r3.u32, regs.r4.u32, regs.r5.u32, regs.f1.f64);
  return true;
}

}  // namespace

bool lifted::TryDirect(Regs& regs, uint32_t address) {
  switch (address) {
    case 0x820988B8:
      // PhysicalPad::Values, folded with the scene's slot 1 (its command
      // list): r3 + 8. Its entry (src/hooks/input_manager.cpp) notes the
      // read for --log_input_reads: that case goes through it.
      if (!ITC_FLAG(native_input) || frame_pacing::GameMessages_LogInputReads()) {
        return false;
      }
      regs.r3.u64 = uint32_t(regs.r3.u32 + 8);
      return true;
    case 0x820988C0:
      // RigidBody::Force, folded with the scene's slot 2 (its render
      // queue): r3 + 64 (src/hooks/vehicle_accessors.cpp).
      if (!ITC_FLAG(native_vehicle_accessors)) {
        return false;
      }
      regs.r3.u64 = uint32_t(regs.r3.u32 + 64);
      return true;
    case 0x8258EDC8:
      return DrawOrderAdd(regs);
    case 0x82090868:
      // Framework +52's slot 3, SceneFrom52 (FramePasses::Record's virtual
      // call), as ITC_FRAMEWORK_WORD (src/hooks/framework.cpp).
      if (!ITC_FLAG(native_framework)) {
        return false;
      }
      regs.r3.u64 = framework::SceneFrom52(regs.r3.u32);
      return true;
    case 0x820944C8: {
      // The app's input source from app + 16 (FindPad), as its entry's
      // AppInputSource where the target is the framework's input manager
      // getter; any other target through the entry (its tail call).
      if (!ITC_FLAG(native_framework)) {
        return false;
      }
      const framework::VirtualCall call = framework::AppInputSourceFrom16Call(regs.r3.u32);
      if (call.target != 0x82090830) {
        return false;
      }
      regs.r3.u64 = framework::InputManagerFrom36(call.object);
      return true;
    }
    case 0x82098FE0:
      // InputManager::GetPhysicalPad, the manager's slot 5 (FindPad), as its
      // entry (src/hooks/input_manager.cpp).
      if (!ITC_FLAG(native_input)) {
        return false;
      }
      regs.r3.u64 =
          input::ManagerPhysicalPad(regs.r3.u32, schema::InputIndex(regs.r4.u32).index());
      return true;
    case 0x8210BA68: {
      // ActionMapper slot 5, the analog value in f1 (PlayerInput::Read), as
      // its entry (src/hooks/action_mappers.cpp), --log_pause_menu's note
      // included.
      if (!ITC_FLAG(native_action_mappers)) {
        return false;
      }
      const uint32_t mapper = regs.r3.u32;
      const uint32_t action = regs.r4.u32;
      lifted::ScalarFloatMode();
      double f1 = 0;
      regs.r3.u64 = action_mappers::AnalogValue(mapper, action, &f1);
      regs.f1.f64 = f1;
      debug::PauseMenuLog_NoteSlotRead(5, mapper, action, uint32_t(regs.lr), regs.f1.f64);
      return true;
    }
    case 0x82169030:
      // RaceStates::DemoTick (attract and demo races), registered always on.
      return race_states::DemoTickDirect(regs);
    default:
      return false;
  }
}
