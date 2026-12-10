// Checks src/net/client.cpp against a running itc-server (docs/multiplayer.md):
// a host and a guest on this machine; the guest's probing search finds the
// host with a ping, joins, the link comes up directly, and both channels
// carry data both ways. Exits 0 when all passed.
//
//   cmake --build itc_recomp/out/build/linux-amd64-release --target itc-server itc_client_check
//   B=itc_recomp/out/build/linux-amd64-release
//   $B/itc-server --port=28802 & $B/itc_client_check 127.0.0.1:28802; kill %1

#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

#include "base/log.h"
#include "net/client.h"

namespace {

int g_failures = 0;

void Check(bool ok, const char* what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) g_failures++;
}

template <typename F>
bool WaitUntil(F done, double seconds = 5) {
  auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
  while (std::chrono::steady_clock::now() < end) {
    if (done()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return done();
}

}  // namespace

int main(int argc, char** argv) {
  base::StartLogFile("-", argc > 2 ? argv[2] : "warn");
  std::string server = argc > 1 ? argv[1] : "127.0.0.1:28800";
  // "relay" as the third argument: both players through the server's relay.
  const bool relay = argc > 3 && std::string(argv[3]) == "relay";
  const net::LinkState up = relay ? net::LinkState::kRelayed : net::LinkState::kDirect;
  net::Client host, guest;
  Check(host.Start({server, "Host", 1, "client_check", relay}) &&
            guest.Start({server, "Guest", 2, "client_check", relay}),
        "start");
  Check(WaitUntil([&] { return host.Connected() && guest.Connected(); }), "welcomed");

  net::master::SessionSettings settings;
  settings.public_slots = 1;
  settings.private_slots = 1;
  settings.contexts = {{2, 3}};
  settings.properties = {{0x10000002, 53}};
  host.Host(settings);
  uint64_t session = 0;
  Check(WaitUntil([&] { return host.HostStatus(&session) == net::Status::kDone; }) && session,
        "host");

  net::master::Search search;
  search.probe = true;
  search.context_filters = {{2, 3}};
  guest.Search(search);
  std::vector<net::master::SearchResult> results;
  Check(WaitUntil([&] { return guest.SearchStatus(&results) != net::Status::kPending; }) &&
            results.size() == 1 && results[0].session == session,
        "probing search finds the host");

  guest.Join(session);
  Check(WaitUntil([&] { return guest.JoinStatus() == net::Status::kDone; }), "join");
  Check(WaitUntil([&] {
          return guest.Link() == up && host.Link() == up;
        }),
        relay ? "link relayed on both sides" : "link direct on both sides");

  // A stream bigger than one segment and the window, both ways.
  std::string big(40000, 0);
  for (size_t i = 0; i < big.size(); i++) big[i] = char('a' + i % 26);
  guest.SendStream(big.data(), big.size());
  host.SendStream("hello guest", 11);
  std::string got_host, got_guest;
  WaitUntil([&] {
    char buffer[4096];
    size_t n;
    while ((n = host.ReceiveStream(buffer, sizeof(buffer))) > 0) got_host.append(buffer, n);
    while ((n = guest.ReceiveStream(buffer, sizeof(buffer))) > 0) got_guest.append(buffer, n);
    return got_host.size() >= big.size() && got_guest.size() >= 11;
  });
  Check(got_host == big, "stream guest to host (40,000 bytes, in order)");
  Check(got_guest == "hello guest", "stream host to guest");

  guest.SendDatagram("dgram", 5);
  char d[64] = {};
  Check(WaitUntil([&] { return host.ReceiveDatagram(d, sizeof(d)) == 5; }) &&
            std::memcmp(d, "dgram", 5) == 0,
        "datagram guest to host");

  guest.CloseLink();
  Check(WaitUntil([&] { return host.Link() == net::LinkState::kClosed; }), "goodbye seen by the host");

  host.Stop();
  guest.Stop();
  std::printf("%s\n", g_failures == 0 ? "all passed" : "FAILED");
  return g_failures == 0 ? 0 : 1;
}
