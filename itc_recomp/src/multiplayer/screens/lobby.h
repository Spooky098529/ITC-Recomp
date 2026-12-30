// The battle's session screen: search, creating a session, the results and
// the lobby (docs/networking/menu-and-lobby.md, "Search, create and lobby").

#pragma once

#include <cstdint>

#include "lifted/lifted.h"

namespace multiplayer::screens {

// sub_822702C0 Screen7::Draw: runs the page the screen is on, once a frame.
void SessionScreenDraw(uint32_t machine, uint32_t dispatcher, const lifted::Args& args);

// sub_82277928 Dialog11::Draw: "Would you like to join this session?".
void JoinDialogDraw(uint32_t machine, uint32_t dispatcher, const lifted::Args& args);
// Its host's points, average and wins, shown in player matches too.
void JoinDialogShowRecord();

}  // namespace multiplayer::screens
