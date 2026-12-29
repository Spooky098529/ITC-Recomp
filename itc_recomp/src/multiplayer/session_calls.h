// What the original's own code still calls of its network manager
// (0x82148000 to 0x82150000) and of the session's end, answered by
// session.h. The lifted functions of those addresses call these.

#pragma once

#include <cstdint>

namespace multiplayer::calls {

// sub_8214B330 Session::SetState: starts what the state stands for, from the
// globals the screens filled in; the time attack's states are only stored.
void SetState(uint32_t state);
// sub_82148FD8 Session::BeginJoin: the match whose id is at 0x826C7828.
void BeginJoin();
// sub_82148B60 Session::SetProperties: the rules at 0x826C727C, changed.
void PublishRules();
// sub_8214D7A0 Network::Receive, for the screens that wait without ticks.
void Receive();

}  // namespace multiplayer::calls
