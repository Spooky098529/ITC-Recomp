// Checks a running itc-server (docs/multiplayer.md) with three clients on
// this machine: a host, a guest and a searcher. It hosts a session, finds it
// (with and without filters, with probes), joins it, relays both ways, fills
// it, leaves and closes it, and checks the version refusal. Prints each step
// and exits 0 when all passed.
//
//   cmake --build itc_recomp/out/build/linux-amd64-release --target itc-server itc_server_check
//   B=itc_recomp/out/build/linux-amd64-release
//   $B/itc-server --port=28801 & $B/itc_server_check 127.0.0.1:28801; kill %1

#include <chrono>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>

#include "net/master_protocol.h"
#include "net/udp_socket.h"

namespace m = net::master;

namespace {

int g_failures = 0;
net::Endpoint g_server;

void Check(bool ok, const char* what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) g_failures++;
}

struct Client {
  net::UdpSocket socket;
  std::string name;

  void Send(const std::vector<uint8_t>& bytes) { socket.Send(g_server, bytes.data(), bytes.size()); }

  // Waits for a message of `type` from the server (others skipped); its
  // bytes after the header.
  std::optional<std::vector<uint8_t>> Wait(m::Type type, int timeout_ms = 1000) {
    auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    uint8_t buffer[2048];
    while (std::chrono::steady_clock::now() < end) {
      socket.Wait(50);
      net::Endpoint from;
      size_t size;
      while ((size = socket.Receive(buffer, sizeof(buffer), &from)) > 0) {
        net::Reader r(buffer, size);
        auto header = m::DecodeHeader(r);
        if (!header || header->type != type) continue;
        size_t rest_size;
        const uint8_t* rest = r.Rest(&rest_size);
        return std::vector<uint8_t>(rest, rest + rest_size);
      }
    }
    return std::nullopt;
  }

  template <typename T>
  std::optional<T> WaitFor(m::Type type, int timeout_ms = 1000) {
    auto bytes = Wait(type, timeout_ms);
    if (!bytes) return std::nullopt;
    net::Reader r(bytes->data(), bytes->size());
    T message;
    if (!m::Decode(r, &message)) return std::nullopt;
    return message;
  }

  // Waits for every part of a search's answer.
  std::vector<m::SearchResult> Results(uint32_t request) {
    std::vector<m::SearchResult> all;
    int parts = -1, got = 0;
    while (parts < 0 || got < parts) {
      auto results = WaitFor<m::Results>(m::Type::kResults);
      if (!results) break;
      if (results->request != request) continue;
      parts = results->parts;
      got++;
      all.insert(all.end(), results->results.begin(), results->results.end());
    }
    return all;
  }

  bool Hello(uint64_t id) {
    m::Hello hello;
    hello.player_id = id;
    hello.player_name = name;
    hello.build = "server_check";
    Send(m::Encode(hello));
    auto welcome = WaitFor<m::Welcome>(m::Type::kWelcome);
    return welcome && welcome->public_address.port == socket.LocalPort();
  }
};

m::SessionSettings Settings() {
  m::SessionSettings s;
  s.public_slots = 1;
  s.private_slots = 1;
  s.flags = 0x2E;
  s.contexts = {{0x800A, 1}, {2, 3}};
  s.properties = {{0x10000002, 53}, {0x20000010, 0x4142434445464748ull}, {0x20000012, 99}};
  return s;
}

}  // namespace

int main(int argc, char** argv) {
  const char* address = argc > 1 ? argv[1] : "127.0.0.1";
  if (!net::Resolve(address, m::kDefaultPort, &g_server)) {
    std::printf("can't resolve %s\n", address);
    return 2;
  }
  Client host, guest, searcher;
  host.name = "Host";
  guest.name = "Guest";
  searcher.name = "Searcher";
  for (Client* c : {&host, &guest, &searcher}) {
    if (!c->socket.Open(0)) {
      std::printf("can't open a socket: %s\n", c->socket.error().c_str());
      return 2;
    }
  }

  Check(host.Hello(1) && guest.Hello(2) && searcher.Hello(3), "hello: welcomed, public address seen");

  m::Host h;
  h.request = 10;
  h.lan_address = net::LanAddress(host.socket.LocalPort());
  h.settings = Settings();
  host.Send(m::Encode(h));
  auto hosted = host.WaitFor<m::Hosted>(m::Type::kHosted);
  Check(hosted && hosted->request == 10 && hosted->session != 0, "host: session made");
  if (!hosted) return 1;

  host.Send(m::Encode(h));
  auto again = host.WaitFor<m::Hosted>(m::Type::kHosted);
  Check(again && again->session == hosted->session, "host again: the same session");

  m::Search search;
  search.request = 20;
  search.probe = true;
  search.context_filters = {{2, 3}};
  searcher.Send(m::Encode(search));
  auto found = searcher.Results(20);
  Check(found.size() == 1 && found[0].session == hosted->session && found[0].host_name == "Host" &&
            found[0].open_slots == 1 && found[0].settings.properties.size() == 3,
        "search: the session found with its settings");
  auto probe = host.WaitFor<m::Probe>(m::Type::kProbe);
  Check(probe && probe->session == hosted->session &&
            probe->searcher_public.port == searcher.socket.LocalPort(),
        "search with probe: the host told the searcher's address");

  search.request = 21;
  search.probe = false;
  search.context_filters = {{2, 4}};
  searcher.Send(m::Encode(search));
  Check(searcher.Results(21).empty(), "search with another game mode: nothing");

  search.request = 22;
  search.context_filters = {};
  search.property_filters = {{0x10000002, 53}};
  host.Send(m::Encode(search));
  Check(host.Results(22).empty(), "search by the host: its own session left out");

  m::Join join;
  join.request = 30;
  join.session = hosted->session;
  join.lan_address = net::LanAddress(guest.socket.LocalPort());
  guest.Send(m::Encode(join));
  auto joined = guest.WaitFor<m::Joined>(m::Type::kJoined);
  Check(joined && joined->session == hosted->session &&
            joined->host_public.port == host.socket.LocalPort() && joined->host_name == "Host",
        "join: the host's address given");
  auto introduce = host.WaitFor<m::Introduce>(m::Type::kIntroduce);
  Check(introduce && introduce->guest_name == "Guest" &&
            introduce->guest_public.port == guest.socket.LocalPort(),
        "join: the host introduced to the guest");
  if (!joined) return 1;

  join.request = 31;
  searcher.Send(m::Encode(join));
  auto full = searcher.WaitFor<m::Error>(m::Type::kError);
  Check(full && full->request == 31 && full->code == m::ErrorCode::kSessionFull,
        "a second join: session full");

  search.request = 23;
  search.property_filters = {};
  searcher.Send(m::Encode(search));
  Check(searcher.Results(23).empty(), "search while the slot is held: nothing");

  m::Relay relay;
  relay.session = hosted->session;
  relay.token = hosted->token;
  relay.payload = {1, 2, 3, 4, 5};
  host.Send(m::Encode(relay));
  auto to_guest = guest.WaitFor<m::Relayed>(m::Type::kRelayed);
  Check(to_guest && to_guest->payload == relay.payload, "relay: host to guest");
  relay.token = joined->token;
  relay.payload = {9, 8, 7};
  guest.Send(m::Encode(relay));
  auto to_host = host.WaitFor<m::Relayed>(m::Type::kRelayed);
  Check(to_host && to_host->payload == relay.payload, "relay: guest to host");
  relay.token = 12345;
  searcher.Send(m::Encode(relay));
  auto refused = searcher.WaitFor<m::Error>(m::Type::kError);
  Check(refused && refused->code == m::ErrorCode::kNotAllowed, "relay with a wrong token: refused");

  m::HostKeepalive keepalive;
  keepalive.session = hosted->session;
  keepalive.token = hosted->token;
  keepalive.filled = 1;
  host.Send(m::Encode(keepalive));
  m::SessionRef leave{hosted->session, joined->token};
  guest.Send(m::Encode(m::Type::kLeave, leave));
  keepalive.filled = 0;
  host.Send(m::Encode(keepalive));
  search.request = 24;
  searcher.Send(m::Encode(search));
  Check(searcher.Results(24).size() == 1, "after the guest left: open again");

  m::SessionRef close{hosted->session, hosted->token};
  host.Send(m::Encode(m::Type::kHostClose, close));
  search.request = 25;
  searcher.Send(m::Encode(search));
  Check(searcher.Results(25).empty(), "after the host closed it: gone");

  host.Send(m::Encode(keepalive));
  auto gone = host.WaitFor<m::Error>(m::Type::kError);
  Check(gone && gone->code == m::ErrorCode::kNoSession, "keepalive for a closed session: no session");

  auto wrong_version = m::Encode(m::Type::kPing, m::Ping{7});
  wrong_version[4] = m::kVersion + 1;
  searcher.Send(wrong_version);
  auto version = searcher.WaitFor<m::Error>(m::Type::kError);
  Check(version && version->code == m::ErrorCode::kVersion, "another protocol version: refused");

  m::Ping ping{42};
  searcher.Send(m::Encode(m::Type::kPing, ping));
  auto pong = searcher.WaitFor<m::Ping>(m::Type::kPong);
  Check(pong && pong->nonce == 42, "ping: answered");

  std::printf("%s\n", g_failures == 0 ? "all passed" : "FAILED");
  return g_failures == 0 ? 0 : 1;
}
