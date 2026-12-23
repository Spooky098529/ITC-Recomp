// The mode manager's tick as plain C++ (mode_tick/modes_tick.h).

#include "mode_tick/modes_tick.h"

#include "guest.h"

#include "base/log.h"
#include "frame_pacing/sim_step.h"
#include "frame_pacing/time_step.h"
#include "game_state/game_state.h"
#include "hooks/lifted_call.h"
#include "lifted/entries.h"
#include "mode_tick/mode_tick.h"
#include "replays/replay_entries.h"
#include "schema/boot_mode.h"
#include "schema/game_modes.h"
#include "schema/mode_tick.h"

#include <initializer_list>

namespace mode_tick {

namespace {

using G = schema::ModeTickGlobals;
constexpr uint32_t kMenuMusic = G::music_names_address();  // "BGM_SYSTEM"
constexpr uint32_t kSignInWatch = G::sign_in_watch_address();

constexpr uint32_t kGlobalMemoryStatus = 0x82294DA0;
constexpr uint32_t kModeCreate = 0x821077A8;
constexpr uint32_t kSetChecks = 0x82106868;
constexpr uint32_t kSetSceneTargetMode = 0x82106740;
constexpr uint32_t kPresenceSetForMode = 0x822934B8;
constexpr uint32_t kMusicPlay = 0x821063B0;
constexpr uint32_t kOnModeChange = 0x8209E7E8;
constexpr uint32_t kSetBlocked = 0x8209F318;

uint32_t Slot(uint32_t object, uint32_t offset) {
  return guest::LoadU32(guest::VtableWord(object) + offset);
}

}  // namespace

uint64_t ModesTick(uint32_t sp, uint64_t r13, uint32_t holder, uint32_t layer) {
  ITC_NATIVE_RUNNING("sub_82107910 Modes::Tick");
  const uint32_t frame = lifted_call::PushFrame(sp, 208);
  auto call = [&](uint32_t function, std::initializer_list<uint64_t> args) {
    return lifted_call::Call(function, frame, r13, args).r3;
  };
  // The once-a-tick callees by their entries (the ones the dispatch table
  // holds for their addresses, every one registered) called directly: the
  // same calls without the table's lookup.
  auto call_entry = [&](lifted::Entry entry, std::initializer_list<uint64_t> args) {
    return entry(lifted_call::Args(frame, r13, args)).r3;
  };
  uint64_t r3 = 0;
  const schema::ModeHolder modes(holder);
  G::set_play_time_frames(G::play_time_frames() + 1);
  if (modes.mode().address == 0) {
    // The first mode: made by type, its settings, then its set-up (slot 0);
    // the layer's slot 1 asked twice.
    call(kGlobalMemoryStatus, {frame + 112});
    r3 = call(kModeCreate, {holder, G::mode_type()});
    modes.set_mode(uint32_t(r3));
    call(kSetChecks, {holder, G::mode_type()});
    call(kSetSceneTargetMode, {holder, G::mode_type()});
    game_state::Enter(G::mode_type());
    r3 = call(kPresenceSetForMode, {G::mode_type()});
    const uint32_t mode = modes.mode().address;
    call(Slot(mode, 0), {mode});
    r3 = call(Slot(layer, 4), {layer});
    G::set_layer_answer_0(uint32_t(r3));
    r3 = call(Slot(layer, 4), {layer});
    G::set_layer_answer_1(uint32_t(r3));
  }
  // The menu music, once, on the first front-end pass.
  if (int32_t(G::music_started()) == 0 && int32_t(G::menu_mode()) == 1) {
    guest::StoreU8(frame + 80, 0);
    guest::StoreU32(frame + 88, 1);
    call(kMusicPlay, {frame + 88, kMenuMusic, frame + 80});
    G::set_music_started(1);
  }
  // The action mappers' update (sub_8210B018, src/hooks/input.cpp's entry).
  call_entry(lifted::entry::e8210B018, {G::mapper_clients()});
  G::set_network_counter(G::network_counter() - 1);
  // Network::Update (sub_8214E268) and SignInWatch::Update (sub_8209EEC8).
  call_entry(lifted::entry::e8214E268, {G::mode_type()});
  call_entry(lifted::entry::e8209EEC8, {kSignInWatch, modes.mode().address});
  // Billboards::FlipRing (sub_8209BD18): its entry runs only this (its r3,
  // not read here, left).
  BillboardsFlipRing();
  // The mode's delegate (+4, slot 0): an 8-byte answer, a byte (change the
  // mode) and the new type.
  const uint32_t delegate = modes.mode().delegate_ptr().address;
  call(Slot(delegate, 0), {frame + 104, delegate});
  guest::StoreU32(frame + 88, guest::LoadU32(frame + 104));
  guest::StoreU32(frame + 92, guest::LoadU32(frame + 108));
  r3 = call_entry(lifted::entry::e8209D130, {0});  // ScreenFades::Update (sub_8209D130)
  if (guest::LoadU8(frame + 88) != 0) {
    // The mode changes: the old one's slot 1 and slot 7 (deleted), the
    // next pass makes the new one.
    // Delta time: no render-only pass steps the old mode's race world.
    if (frame_pacing::DeltaTimeOn()) {
      frame_pacing::SimStep_OnModeChange();
      // The replay's entries stop recording and playing (the kept and saved
      // ones stay for the theater and the save screens).
      replays::EndRecording();
      replays::EndPlayback();
    }
    G::set_old_mode_type(G::mode_type());
    G::set_mode_type(guest::LoadU32(frame + 92));
    uint32_t mode = modes.mode().address;
    r3 = call(Slot(mode, 4), {mode});
    mode = modes.mode().address;
    r3 = mode;
    if (mode != 0) {
      r3 = call(Slot(mode, 28), {mode, 1});
    }
    modes.set_mode(0u);
    call(kOnModeChange, {kSignInWatch});
    call(kSetBlocked, {0});
    r3 = call(kGlobalMemoryStatus, {frame + 112});
  }
  // Whether the type is a front-end one (2, 4 to 10, 12); when that turns
  // off after the music started, the music player's slot 5 with 1.
  const int32_t type = int32_t(G::mode_type());
  const uint32_t menu = (type == 2 || (type >= 4 && type <= 10) || type == 12) ? 1 : 0;
  G::set_menu_mode(menu);
  if (int32_t(G::music_started()) == 1 && menu == 0) {
    guest::StoreU32(frame + 96, 1);
    const uint32_t player = G::music_player();
    r3 = call(Slot(player, 20), {player, frame + 96});
    G::set_music_started(0);
  }
  return r3;
}

}  // namespace mode_tick
