// The game's connection to the multiplayer server: the settings, logging in
// and the messages (net/messages.h). Knows nothing of the game's own state:
// session.h does. Main thread only; nothing here waits.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>

#include "multiplayer/net/messages.h"

namespace multiplayer {

// The server's port when the setting names none.
constexpr uint16_t kUsualPort = 21006;

// Whether the main menu's Multiplayer item can be chosen: a server and a
// valid player_name are set, and no mod is loaded.
bool Available();

enum class Online : uint8_t {
  kOff,         // not asked for
  kConnecting,  // finding the server, connecting or logging in
  kYes,
  kFailed,      // see WhyFailed; GoOnline tries again
};
enum class Failure : uint8_t {
  kNone,
  kNoServer,     // not found, or no answer
  kVersion,      // the server speaks another version
  kFull,
  kBadName,
  kNameTaken,
  kElsewhere,    // this key logged in somewhere else
  kKeyFile,      // multiplayer.key can't be read or made
  kLost,         // was online: nothing heard for too long
};

void GoOnline();   // nothing when connecting or online
void GoOffline();  // tells the server; leaves any match
// GoOffline for the program's end: waits up to 0.3 s for the server to have
// it. From any thread.
void Shutdown();
Online State();
Failure WhyFailed();

// Receives and sends. Once a main loop pass, before the game's tick,
// render-only passes too; and wherever the game waits without passes.
void Update();

uint64_t PlayerId();               // 0 until online
const std::string& PlayerName();   // the player_name setting
uint32_t PlayerRegion();           // the player_flag setting, as an Xbox profile has it

// The server's clock in microseconds; it never goes back. 0 until online.
net::Micros ServerNow();
net::Micros RoundTrip();

// What came, oldest first. Going offline or failing drops what's left.
using Event = std::variant<net::MatchCreated, net::Listings, net::JoinAnswer, net::OpponentJoined,
                           net::OpponentLeft, net::RulesChanged, net::Car, net::Ready,
                           net::RaceSetup, net::RoundStart, net::CarUpdate, net::RoundResult,
                           net::Hit, net::OwnRecord, net::RankedResult, net::Board>;
std::optional<Event> NextEvent();

// False when not online. CarUpdate and Ping go unreliably, the rest reliably.
bool SendBytes(const net::Bytes& message, bool reliable);
template <class M>
bool Send(const M& message) {
  return SendBytes(net::Write(message), M::kType != net::Type::kCarUpdate);
}

}  // namespace multiplayer
