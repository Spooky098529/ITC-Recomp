// The master server's protocol (docs/multiplayer.md, "The master server"):
// what the game and itc-server send each other over UDP. The master server
// takes Xbox Live's place in finding players: hosts register their session,
// searches list open ones, and a join introduces the two players so they can
// reach each other directly (or through the server's relay). Race traffic
// goes between the players, never through here unless relayed.
//
// Every message starts with the same 8-byte header (Header), then its own
// fields, all little-endian (net/wire.h). A message is one datagram of at
// most kMaxMessage bytes.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "net/wire.h"

namespace net::master {

// "ITCM" in the first four bytes.
inline constexpr uint32_t kMagic = 0x4D435449;
// Bumped whenever a message changes; the server refuses other versions.
inline constexpr uint8_t kVersion = 1;
inline constexpr uint16_t kDefaultPort = 28800;
inline constexpr size_t kMaxMessage = 1200;

// What the game's search and session calls can hold: XSessionSearchEx asks
// for at most 10 results (sub_82148D00), and the host's session has 10
// properties and 3 contexts (sub_82148B60).
inline constexpr size_t kMaxResults = 10;
inline constexpr size_t kMaxProperties = 16;
inline constexpr size_t kMaxContexts = 8;
inline constexpr size_t kMaxFilters = 16;

// How often a client tells the server it's still there (which also keeps
// its router's port open), and how long the server waits before dropping
// it.
inline constexpr int kKeepaliveSeconds = 5;
inline constexpr int kSessionTimeoutSeconds = 30;
// How long a join holds a slot before the host says the guest arrived.
inline constexpr int kReservationSeconds = 20;

enum class Type : uint8_t {
  // The game to the server.
  kHello = 1,          // Hello: who's here; answered by kWelcome.
  kHost = 2,           // Host: makes a session; answered by kHosted.
  kHostUpdate = 3,     // HostUpdate: the host's new settings (XSessionModify).
  kHostKeepalive = 4,  // HostKeepalive: the host is still there.
  kHostClose = 5,      // SessionRef: the host ended the session.
  kSearch = 6,         // Search: answered by kResults.
  kJoin = 7,           // Join: answered by kJoined, and kIntroduce to the host.
  kRelay = 8,          // Relay: a packet for the other player of a session.
  kPing = 9,           // Ping: answered by kPong.
  kLeave = 10,         // SessionRef: the guest left.

  // The server to the game.
  kWelcome = 64,    // Welcome
  kHosted = 65,     // Hosted
  kResults = 66,    // Results (one or more datagrams for one search)
  kJoined = 67,     // Joined
  kIntroduce = 68,  // Introduce: to the host, a guest is coming.
  kRelayed = 69,    // Relayed: a packet from the other player.
  kPong = 70,       // Ping, echoed.
  kError = 71,      // Error
  kProbe = 72,      // Probe: to a host, a quick match search wants its ping.
};

enum class ErrorCode : uint8_t {
  kNone = 0,
  kVersion = 1,         // Not this server's protocol version.
  kNoSession = 2,       // The session isn't there (any more).
  kSessionFull = 3,     // No open slot.
  kNotAllowed = 4,      // Wrong token, or a request the sender can't make.
  kServerFull = 5,      // The server's limit on sessions.
  kTooManySessions = 6, // This address's limit on sessions.
  kBadMessage = 7,      // Couldn't be read.
  kRelayOff = 8,        // This server doesn't relay.
};

const char* ErrorText(ErrorCode code);

struct Header {
  Type type{};
  uint8_t version = kVersion;
};

// One of the game's session properties (XUSER_PROPERTY): a 32- or 64-bit
// value by id (the id's top nibble says which: 1 is 32-bit, 2 is 64-bit).
struct Property {
  uint32_t id = 0;
  uint64_t value = 0;
};

// One of the game's session contexts (XUSER_CONTEXT).
struct Context {
  uint32_t id = 0;
  uint32_t value = 0;
};

// What a host says about its session, as the game's XSessionCreate and
// properties give it.
struct SessionSettings {
  uint8_t public_slots = 0;
  uint8_t private_slots = 0;
  // The game's create flags (XSESSION_CREATE_*), kept for the guest's side.
  uint32_t flags = 0;
  std::vector<Context> contexts;
  std::vector<Property> properties;
};

struct Hello {
  // A number the game makes once and keeps (its stand-in XUID).
  uint64_t player_id = 0;
  std::string player_name;
  // The game's build, for the log (the protocol version is the check).
  std::string build;
};

struct Welcome {
  // The address the server sees: the player's router, to other players.
  Endpoint public_address;
  std::string server_name;
  bool relay_allowed = false;
};

struct Host {
  uint32_t request = 0;
  // The host's address on its own network, for a guest behind the same
  // router (the public address reaches it from outside only).
  Endpoint lan_address;
  SessionSettings settings;
};

struct Hosted {
  uint32_t request = 0;
  uint64_t session = 0;
  // Only this host may update or close the session, or relay in it.
  uint64_t token = 0;
};

struct HostUpdate {
  uint64_t session = 0;
  uint64_t token = 0;
  SessionSettings settings;
};

struct HostKeepalive {
  uint64_t session = 0;
  uint64_t token = 0;
  // Slots taken by players who arrived (the host not counted).
  uint8_t filled = 0;
};

// The host's close or the guest's leave.
struct SessionRef {
  uint64_t session = 0;
  uint64_t token = 0;
};

struct Search {
  uint32_t request = 0;
  uint8_t max_results = kMaxResults;
  // Ask each host found to probe the searcher, so the searcher can measure
  // its ping to them (quick match picks the nearest).
  bool probe = false;
  // Sessions must have these contexts and properties with these values
  // (each id given once; one not given matches anything).
  std::vector<Context> context_filters;
  std::vector<Property> property_filters;
};

struct SearchResult {
  uint64_t session = 0;
  uint64_t host_player_id = 0;
  std::string host_name;
  Endpoint host_public;
  Endpoint host_lan;
  uint8_t open_slots = 0;
  SessionSettings settings;
};

struct Results {
  uint32_t request = 0;
  // This datagram's number and how many the search's answer takes.
  uint8_t part = 0;
  uint8_t parts = 1;
  std::vector<SearchResult> results;
};

struct Join {
  uint32_t request = 0;
  uint64_t session = 0;
  Endpoint lan_address;
};

struct Joined {
  uint32_t request = 0;
  uint64_t session = 0;
  // The guest's token for relaying and leaving.
  uint64_t token = 0;
  uint64_t host_player_id = 0;
  std::string host_name;
  Endpoint host_public;
  Endpoint host_lan;
  SessionSettings settings;
};

struct Introduce {
  uint64_t session = 0;
  uint64_t guest_player_id = 0;
  std::string guest_name;
  Endpoint guest_public;
  Endpoint guest_lan;
};

struct Probe {
  uint64_t session = 0;
  Endpoint searcher_public;
  Endpoint searcher_lan;
};

struct Relay {
  uint64_t session = 0;
  uint64_t token = 0;
  std::vector<uint8_t> payload;
};

struct Relayed {
  uint64_t session = 0;
  std::vector<uint8_t> payload;
};

struct Ping {
  uint64_t nonce = 0;
};

struct Error {
  uint32_t request = 0;
  // The message refused.
  Type refused{};
  ErrorCode code = ErrorCode::kNone;
};

// Writing: the header, then the message's fields.
std::vector<uint8_t> Encode(const Hello& m);
std::vector<uint8_t> Encode(const Welcome& m);
std::vector<uint8_t> Encode(const Host& m);
std::vector<uint8_t> Encode(const Hosted& m);
std::vector<uint8_t> Encode(const HostUpdate& m);
std::vector<uint8_t> Encode(const HostKeepalive& m);
std::vector<uint8_t> Encode(Type type, const SessionRef& m);  // kHostClose or kLeave
std::vector<uint8_t> Encode(const Search& m);
std::vector<uint8_t> Encode(const Results& m);
std::vector<uint8_t> Encode(const Join& m);
std::vector<uint8_t> Encode(const Joined& m);
std::vector<uint8_t> Encode(const Introduce& m);
std::vector<uint8_t> Encode(const Probe& m);
std::vector<uint8_t> Encode(const Relay& m);
std::vector<uint8_t> Encode(const Relayed& m);
std::vector<uint8_t> Encode(Type type, const Ping& m);  // kPing or kPong
std::vector<uint8_t> Encode(const Error& m);

// The size a search result takes in a Results datagram.
size_t EncodedSize(const SearchResult& r);
// A search's results split into datagrams that fit kMaxMessage.
std::vector<std::vector<uint8_t>> EncodeResults(uint32_t request,
                                                const std::vector<SearchResult>& results);

// Reading: the header (nullopt when it isn't ours), then the message's
// fields from a reader past the header (false when it doesn't read).
std::optional<Header> DecodeHeader(Reader& r);
bool Decode(Reader& r, Hello* m);
bool Decode(Reader& r, Welcome* m);
bool Decode(Reader& r, Host* m);
bool Decode(Reader& r, Hosted* m);
bool Decode(Reader& r, HostUpdate* m);
bool Decode(Reader& r, HostKeepalive* m);
bool Decode(Reader& r, SessionRef* m);
bool Decode(Reader& r, Search* m);
bool Decode(Reader& r, Results* m);
bool Decode(Reader& r, Join* m);
bool Decode(Reader& r, Joined* m);
bool Decode(Reader& r, Introduce* m);
bool Decode(Reader& r, Probe* m);
bool Decode(Reader& r, Relay* m);
bool Decode(Reader& r, Relayed* m);
bool Decode(Reader& r, Ping* m);
bool Decode(Reader& r, Error* m);

// Whether a session's settings pass a search's filters.
bool Matches(const SessionSettings& settings, const Search& search);

}  // namespace net::master
