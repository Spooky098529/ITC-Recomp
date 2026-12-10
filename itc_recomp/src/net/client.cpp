#include "net/client.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <format>
#include <deque>
#include <mutex>
#include <optional>
#include <random>
#include <thread>

#include "base/log.h"
#include "net/peer_protocol.h"
#include "net/udp_socket.h"

namespace net {

namespace m = master;
namespace p = peer;

namespace {

using Clock = std::chrono::steady_clock;

double Since(Clock::time_point t) {
  return std::chrono::duration<double>(Clock::now() - t).count();
}

uint64_t Micros() {
  return uint64_t(
      std::chrono::duration_cast<std::chrono::microseconds>(Clock::now().time_since_epoch())
          .count());
}

// How long the client tries before giving up on an answer.
constexpr double kRetrySeconds = 1.0;
constexpr int kTries = 5;
// How long a probing search waits for the hosts' pongs.
constexpr double kProbeSeconds = 0.8;
// How long hole punching is tried before the relay.
constexpr double kPunchSeconds = 3.0;
// How long the link waits for anything from the other player.
constexpr double kLinkTimeoutSeconds = 20.0;
// Stream sending: the most bytes in flight, and when to send them again.
constexpr size_t kStreamWindow = 16 * 1024;
constexpr double kStreamResendSeconds = 0.2;
constexpr size_t kMaxDatagramsQueued = 256;

// A request waiting for its answer.
struct Pending {
  bool active = false;
  uint32_t request = 0;
  int tries = 0;
  Clock::time_point sent;
  std::vector<uint8_t> message;
};

}  // namespace

struct Client::State {
  mutable std::mutex mutex;
  std::thread thread;
  std::atomic<bool> stop{false};
  bool started = false;

  ClientConfig config;
  UdpSocket socket;
  Endpoint server;
  Endpoint lan;
  std::mt19937_64 random{std::random_device{}()};
  uint32_t next_request = 1;

  // The master server.
  bool welcomed = false;
  bool relay_allowed = false;
  Endpoint public_address;
  Clock::time_point last_hello;
  Clock::time_point last_keepalive;
  m::ErrorCode error = m::ErrorCode::kNone;

  // Hosting.
  Status host_status = Status::kIdle;
  Pending host_request;
  uint64_t session = 0;
  uint64_t host_token = 0;
  uint8_t filled = 0;

  // Searching.
  Status search_status = Status::kIdle;
  Pending search_request;
  bool search_probe = false;
  int search_parts = -1;
  int search_parts_got = 0;
  Clock::time_point probe_started;
  int probe_rounds = 0;
  std::vector<m::SearchResult> search_results;
  std::vector<double> search_ping;  // seconds, < 0 none yet

  // Joining.
  Status join_status = Status::kIdle;
  Pending join_request;
  m::Joined joined;
  uint64_t guest_token = 0;

  // The peer link.
  LinkState link = LinkState::kNone;
  uint64_t link_session = 0;
  std::vector<Endpoint> candidates;  // where the other player may be
  Endpoint peer;
  Clock::time_point punch_started;
  Clock::time_point last_punch;
  Clock::time_point last_heard;
  std::deque<std::vector<uint8_t>> datagrams;
  // The stream: what's sent and not yet acknowledged starts at send_base.
  std::deque<uint8_t> send_buffer;
  uint32_t send_base = 0;
  uint32_t send_next = 0;
  Clock::time_point last_send_progress;
  uint32_t receive_next = 0;
  std::deque<uint8_t> receive_buffer;

  // Thread side.
  void Run();
  void Tick();
  void HandleServer(Reader& r, m::Type type);
  void HandlePeer(const Endpoint& from, const uint8_t* data, size_t size, bool relayed);
  void SendServer(const std::vector<uint8_t>& bytes) {
    socket.Send(server, bytes.data(), bytes.size());
  }
  void SendRequest(Pending& pending, std::vector<uint8_t> message, uint32_t request) {
    pending.active = true;
    pending.request = request;
    pending.tries = 1;
    pending.sent = Clock::now();
    pending.message = std::move(message);
    SendServer(pending.message);
  }
  // Retries; false when out of tries.
  bool Retry(Pending& pending) {
    if (!pending.active || Since(pending.sent) < kRetrySeconds) {
      return true;
    }
    if (pending.tries >= kTries) {
      pending.active = false;
      return false;
    }
    pending.tries++;
    pending.sent = Clock::now();
    SendServer(pending.message);
    return true;
  }
  std::vector<uint8_t> PeerHeader(p::Type type) const {
    Writer w;
    w.U32(p::kMagic);
    w.U8(p::kVersion);
    w.U8(uint8_t(type));
    w.U64(link_session);
    return w.bytes();
  }
  void SendPeerPacket(const std::vector<uint8_t>& bytes);
  void SendProbePing(const m::SearchResult& result, size_t index) {
    Writer w;
    w.U32(p::kMagic);
    w.U8(p::kVersion);
    w.U8(uint8_t(p::Type::kPing));
    w.U64(result.session);
    w.U64(index);
    w.U64(Micros());
    SendPeerTo(result.host_public, w.bytes());
    if (!result.host_lan.IsZero() && !(result.host_lan == result.host_public)) {
      SendPeerTo(result.host_lan, w.bytes());
    }
  }
  void SendPeerTo(const Endpoint& to, const std::vector<uint8_t>& bytes) {
    socket.Send(to, bytes.data(), bytes.size());
  }
  void StartLink(uint64_t session, std::vector<Endpoint> where);
  void SendStreamSegments(bool resend);
  void ResetLink() {
    link = LinkState::kNone;
    link_session = 0;
    candidates.clear();
    datagrams.clear();
    send_buffer.clear();
    send_base = send_next = 0;
    receive_next = 0;
    receive_buffer.clear();
  }
};

Client& Client::Get() {
  static Client client;
  return client;
}

Client::Client() : state_(std::make_unique<State>()) {}

Client::~Client() { Stop(); }

bool Client::Start(const ClientConfig& config) {
  State& s = *state_;
  Stop();
  std::lock_guard lock(s.mutex);
  s.config = config;
  if (!Resolve(config.master_server, m::kDefaultPort, &s.server)) {
    ITC_LOG_ERROR("multiplayer: can't resolve the master server {}", config.master_server);
    return false;
  }
  if (!s.socket.Open(0)) {
    ITC_LOG_ERROR("multiplayer: can't open a UDP socket: {}", s.socket.error());
    return false;
  }
  s.lan = LanAddress(s.socket.LocalPort());
  s.stop = false;
  s.started = true;
  s.welcomed = false;
  s.last_hello = {};
  ITC_LOG_INFO("multiplayer: master server {} ({}), our port {}, LAN address {}",
               config.master_server, s.server.ToString(), s.socket.LocalPort(), s.lan.ToString());
  s.thread = std::thread([&s] { s.Run(); });
  return true;
}

void Client::Stop() {
  State& s = *state_;
  if (!s.started) {
    return;
  }
  CloseLink();
  CloseHost();
  Leave();
  s.stop = true;
  if (s.thread.joinable()) {
    s.thread.join();
  }
  std::lock_guard lock(s.mutex);
  s.socket.Close();
  s.started = false;
}

bool Client::Started() const {
  std::lock_guard lock(state_->mutex);
  return state_->started;
}

bool Client::Connected() const {
  std::lock_guard lock(state_->mutex);
  return state_->welcomed;
}

Endpoint Client::PublicAddress() const {
  std::lock_guard lock(state_->mutex);
  return state_->public_address;
}

m::ErrorCode Client::error() const {
  std::lock_guard lock(state_->mutex);
  return state_->error;
}

void Client::Host(const m::SessionSettings& settings) {
  State& s = *state_;
  std::lock_guard lock(s.mutex);
  m::Host host;
  host.request = s.next_request++;
  host.lan_address = s.lan;
  host.settings = settings;
  s.host_status = Status::kPending;
  s.session = 0;
  s.filled = 0;
  s.SendRequest(s.host_request, m::Encode(host), host.request);
}

Status Client::HostStatus(uint64_t* session) const {
  std::lock_guard lock(state_->mutex);
  if (session) *session = state_->session;
  return state_->host_status;
}

void Client::UpdateHost(const m::SessionSettings& settings) {
  State& s = *state_;
  std::lock_guard lock(s.mutex);
  if (s.session == 0) return;
  m::HostUpdate update{s.session, s.host_token, settings};
  s.SendServer(m::Encode(update));
}

void Client::SetFilled(uint8_t filled) {
  std::lock_guard lock(state_->mutex);
  state_->filled = filled;
}

void Client::CloseHost() {
  State& s = *state_;
  std::lock_guard lock(s.mutex);
  if (s.session != 0) {
    m::SessionRef ref{s.session, s.host_token};
    s.SendServer(m::Encode(m::Type::kHostClose, ref));
  }
  s.session = 0;
  s.host_token = 0;
  s.host_request.active = false;
  s.host_status = Status::kIdle;
}

void Client::Search(const m::Search& search) {
  State& s = *state_;
  std::lock_guard lock(s.mutex);
  m::Search request = search;
  request.request = s.next_request++;
  s.search_status = Status::kPending;
  s.search_probe = request.probe;
  s.search_parts = -1;
  s.search_parts_got = 0;
  s.search_results.clear();
  s.search_ping.clear();
  s.SendRequest(s.search_request, m::Encode(request), request.request);
}

Status Client::SearchStatus(std::vector<m::SearchResult>* results) const {
  std::lock_guard lock(state_->mutex);
  if (results) *results = state_->search_results;
  return state_->search_status;
}

void Client::Join(uint64_t session) {
  State& s = *state_;
  std::lock_guard lock(s.mutex);
  m::Join join;
  join.request = s.next_request++;
  join.session = session;
  join.lan_address = s.lan;
  s.join_status = Status::kPending;
  s.guest_token = 0;
  s.SendRequest(s.join_request, m::Encode(join), join.request);
}

Status Client::JoinStatus(m::Joined* joined) const {
  std::lock_guard lock(state_->mutex);
  if (joined) *joined = state_->joined;
  return state_->join_status;
}

void Client::Leave() {
  State& s = *state_;
  std::lock_guard lock(s.mutex);
  if (s.guest_token != 0) {
    m::SessionRef ref{s.joined.session, s.guest_token};
    s.SendServer(m::Encode(m::Type::kLeave, ref));
  }
  s.guest_token = 0;
  s.join_request.active = false;
  s.join_status = Status::kIdle;
}

LinkState Client::Link() const {
  std::lock_guard lock(state_->mutex);
  return state_->link;
}

Endpoint Client::PeerAddress() const {
  std::lock_guard lock(state_->mutex);
  return state_->peer;
}

bool Client::SendDatagram(const void* data, size_t size) {
  State& s = *state_;
  std::lock_guard lock(s.mutex);
  if ((s.link != LinkState::kDirect && s.link != LinkState::kRelayed) || size > p::kMaxPayload) {
    return false;
  }
  Writer w;
  auto header = s.PeerHeader(p::Type::kDatagram);
  w.Bytes(header.data(), header.size());
  w.Bytes(data, size);
  s.SendPeerPacket(w.bytes());
  return true;
}

size_t Client::ReceiveDatagram(void* buffer, size_t capacity) {
  State& s = *state_;
  std::lock_guard lock(s.mutex);
  if (s.datagrams.empty()) return 0;
  std::vector<uint8_t> d = std::move(s.datagrams.front());
  s.datagrams.pop_front();
  size_t size = std::min(capacity, d.size());
  std::memcpy(buffer, d.data(), size);
  return size;
}

bool Client::SendStream(const void* data, size_t size) {
  State& s = *state_;
  std::lock_guard lock(s.mutex);
  if (s.link == LinkState::kNone || s.link == LinkState::kClosed) {
    return false;
  }
  const auto* bytes = static_cast<const uint8_t*>(data);
  s.send_buffer.insert(s.send_buffer.end(), bytes, bytes + size);
  // Sent now if the link is up; else once it is.
  if (s.link == LinkState::kDirect || s.link == LinkState::kRelayed) {
    s.SendStreamSegments(false);
  }
  return true;
}

size_t Client::ReceiveStream(void* buffer, size_t capacity) {
  State& s = *state_;
  std::lock_guard lock(s.mutex);
  size_t size = std::min(capacity, s.receive_buffer.size());
  std::copy_n(s.receive_buffer.begin(), size, static_cast<uint8_t*>(buffer));
  s.receive_buffer.erase(s.receive_buffer.begin(), s.receive_buffer.begin() + ptrdiff_t(size));
  return size;
}

size_t Client::StreamAvailable() const {
  std::lock_guard lock(state_->mutex);
  return state_->receive_buffer.size();
}

void Client::CloseLink() {
  State& s = *state_;
  std::lock_guard lock(s.mutex);
  if (s.link == LinkState::kDirect || s.link == LinkState::kRelayed) {
    s.SendPeerPacket(s.PeerHeader(p::Type::kBye));
  }
  s.ResetLink();
}

// The thread.

void Client::State::Run() {
  uint8_t buffer[2048];
  while (!stop) {
    socket.Wait(10);
    std::lock_guard lock(mutex);
    Endpoint from;
    size_t size;
    while ((size = socket.Receive(buffer, sizeof(buffer), &from)) > 0) {
      Reader r(buffer, size);
      if (from == server) {
        auto header = m::DecodeHeader(r);
        if (header) {
          HandleServer(r, header->type);
        }
        continue;
      }
      HandlePeer(from, buffer, size, false);
    }
    Tick();
  }
}

void Client::State::Tick() {
  // Hello until welcomed, then keepalives.
  if (!welcomed) {
    if (Since(last_hello) >= kRetrySeconds) {
      m::Hello hello{config.player_id, config.player_name, config.build};
      SendServer(m::Encode(hello));
      last_hello = Clock::now();
    }
  } else if (Since(last_keepalive) >= m::kKeepaliveSeconds) {
    if (session != 0) {
      m::HostKeepalive keepalive{session, host_token, filled};
      SendServer(m::Encode(keepalive));
    } else {
      SendServer(m::Encode(m::Type::kPing, m::Ping{random()}));
    }
    last_keepalive = Clock::now();
  }

  if (!Retry(host_request) && host_status == Status::kPending) {
    host_status = Status::kFailed;
    ITC_LOG_WARN("multiplayer: no answer from the master server to hosting");
  }
  if (!Retry(join_request) && join_status == Status::kPending) {
    join_status = Status::kFailed;
    ITC_LOG_WARN("multiplayer: no answer from the master server to joining");
  }
  if (search_status == Status::kPending) {
    if (search_request.active && !Retry(search_request)) {
      search_status = Status::kFailed;
      ITC_LOG_WARN("multiplayer: no answer from the master server to a search");
    } else if (!search_request.active && search_parts >= 0 &&
               (!search_probe || Since(probe_started) >= kProbeSeconds)) {
      // Nearest first; those that didn't answer the ping after, in the
      // server's order.
      std::vector<size_t> order(search_results.size());
      for (size_t i = 0; i < order.size(); i++) order[i] = i;
      if (search_probe) {
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
          double pa = search_ping[a], pb = search_ping[b];
          if ((pa < 0) != (pb < 0)) return pb < 0;
          return pa >= 0 && pa < pb;
        });
      }
      std::vector<m::SearchResult> sorted;
      for (size_t i : order) {
        sorted.push_back(search_results[i]);
        if (search_probe) {
          ITC_LOG_INFO("multiplayer: found {} at {}, ping {}", search_results[i].host_name,
                       search_results[i].host_public.ToString(),
                       search_ping[i] < 0 ? std::string("none")
                                          : std::format("{:.0f} ms", search_ping[i] * 1000));
        }
      }
      search_results = std::move(sorted);
      search_status = Status::kDone;
    } else if (search_probe && search_parts >= 0 && search_parts_got >= search_parts &&
               probe_rounds < 3 && Since(probe_started) >= 0.25 * probe_rounds) {
      // The pings again at 0.25 and 0.5 s (one may be lost, and the host's
      // own ping may open its router only after our first arrived).
      for (size_t i = 0; i < search_results.size(); i++) {
        SendProbePing(search_results[i], i);
      }
      probe_rounds++;
    }
  }

  // The link.
  if (link == LinkState::kPunching) {
    if (Since(last_punch) >= 0.1) {
      for (const Endpoint& e : candidates) {
        Writer w;
        auto header = PeerHeader(p::Type::kPunch);
        w.Bytes(header.data(), header.size());
        w.U64(config.player_id);
        SendPeerTo(e, w.bytes());
      }
      last_punch = Clock::now();
    }
    if (Since(punch_started) >= kPunchSeconds) {
      if (relay_allowed) {
        link = LinkState::kRelayed;
        last_heard = Clock::now();
        ITC_LOG_INFO("multiplayer: the other player can't be reached directly: through the relay");
        SendStreamSegments(true);
      } else {
        link = LinkState::kClosed;
        ITC_LOG_WARN("multiplayer: the other player can't be reached, and the server doesn't relay");
      }
    }
  }
  if (link == LinkState::kDirect || link == LinkState::kRelayed) {
    if (Since(last_heard) >= kLinkTimeoutSeconds) {
      link = LinkState::kClosed;
      ITC_LOG_WARN("multiplayer: nothing from the other player for {} s: link closed",
                   int(kLinkTimeoutSeconds));
    } else if (send_next != send_base && Since(last_send_progress) >= kStreamResendSeconds) {
      SendStreamSegments(true);
    }
  }
}

void Client::State::HandleServer(Reader& r, m::Type type) {
  switch (type) {
    case m::Type::kWelcome: {
      m::Welcome w;
      if (!m::Decode(r, &w)) return;
      if (!welcomed) {
        ITC_LOG_INFO("multiplayer: welcomed by {} as {} (relay {})", w.server_name,
                     w.public_address.ToString(), w.relay_allowed ? "on" : "off");
      }
      welcomed = true;
      relay_allowed = w.relay_allowed;
      public_address = w.public_address;
      last_keepalive = Clock::now();
      break;
    }
    case m::Type::kHosted: {
      m::Hosted h;
      if (!m::Decode(r, &h) || !host_request.active || h.request != host_request.request) return;
      host_request.active = false;
      session = h.session;
      host_token = h.token;
      host_status = Status::kDone;
      ITC_LOG_INFO("multiplayer: hosting session {:016x}", session);
      break;
    }
    case m::Type::kResults: {
      m::Results res;
      if (!m::Decode(r, &res) || search_status != Status::kPending ||
          res.request != search_request.request) {
        return;
      }
      search_request.active = false;
      search_parts = res.parts;
      search_parts_got++;
      for (auto& result : res.results) {
        search_results.push_back(result);
        search_ping.push_back(-1);
      }
      if (search_parts_got >= search_parts) {
        // Each host found is pinged at its public address and its LAN one;
        // the host, told by the server, pings us back, which opens both
        // routers.
        probe_started = Clock::now();
        probe_rounds = 0;
      }
      break;
    }
    case m::Type::kJoined: {
      m::Joined j;
      if (!m::Decode(r, &j) || !join_request.active || j.request != join_request.request) return;
      join_request.active = false;
      joined = j;
      guest_token = j.token;
      join_status = Status::kDone;
      ITC_LOG_INFO("multiplayer: joined {}'s session {:016x} at {} (LAN {})", j.host_name, j.session,
                   j.host_public.ToString(), j.host_lan.ToString());
      std::vector<Endpoint> where{j.host_public};
      if (!j.host_lan.IsZero() && !(j.host_lan == j.host_public)) where.push_back(j.host_lan);
      StartLink(j.session, where);
      break;
    }
    case m::Type::kIntroduce: {
      m::Introduce i;
      if (!m::Decode(r, &i) || i.session != session || session == 0) return;
      ITC_LOG_INFO("multiplayer: {} at {} (LAN {}) is joining", i.guest_name,
                   i.guest_public.ToString(), i.guest_lan.ToString());
      std::vector<Endpoint> where{i.guest_public};
      if (!i.guest_lan.IsZero() && !(i.guest_lan == i.guest_public)) where.push_back(i.guest_lan);
      StartLink(session, where);
      break;
    }
    case m::Type::kProbe: {
      m::Probe probe;
      if (!m::Decode(r, &probe) || probe.session != session || session == 0) return;
      // Opens our router to the searcher; it answers with nothing we need.
      Writer w;
      w.U32(p::kMagic);
      w.U8(p::kVersion);
      w.U8(uint8_t(p::Type::kPing));
      w.U64(session);
      w.U64(~uint64_t(0));
      w.U64(Micros());
      SendPeerTo(probe.searcher_public, w.bytes());
      break;
    }
    case m::Type::kRelayed: {
      m::Relayed relayed;
      if (!m::Decode(r, &relayed) || relayed.session != link_session) return;
      HandlePeer(server, relayed.payload.data(), relayed.payload.size(), true);
      break;
    }
    case m::Type::kError: {
      m::Error e;
      if (!m::Decode(r, &e)) return;
      error = e.code;
      ITC_LOG_WARN("multiplayer: the master server refused {}: {}", int(e.refused),
                   m::ErrorText(e.code));
      if (e.code == m::ErrorCode::kNotAllowed &&
          (e.refused == m::Type::kHost || e.refused == m::Type::kSearch ||
           e.refused == m::Type::kJoin)) {
        // The server forgot us (restarted): hello again, and the request is
        // tried again by its retry.
        welcomed = false;
        last_hello = {};
        return;
      }
      if (e.refused == m::Type::kHost && host_request.active && e.request == host_request.request) {
        host_request.active = false;
        host_status = Status::kFailed;
      } else if (e.refused == m::Type::kSearch && search_request.active &&
                 e.request == search_request.request) {
        search_request.active = false;
        search_status = Status::kFailed;
      } else if (e.refused == m::Type::kJoin && join_request.active &&
                 e.request == join_request.request) {
        join_request.active = false;
        join_status = Status::kFailed;
      } else if (e.refused == m::Type::kHostKeepalive && session != 0) {
        // Our session expired on the server: register it again.
        session = 0;
        host_status = Status::kFailed;
      } else if (e.code == m::ErrorCode::kVersion) {
        welcomed = false;
      }
      break;
    }
    case m::Type::kPong:
      break;
    default:
      break;
  }
}

void Client::State::StartLink(uint64_t s, std::vector<Endpoint> where) {
  // Keep a link that's already up with the same player (a repeated
  // introduction).
  if (link_session == s && (link == LinkState::kDirect || link == LinkState::kRelayed)) {
    return;
  }
  ResetLink();
  link_session = s;
  candidates = std::move(where);
  link = LinkState::kPunching;
  punch_started = Clock::now();
  if (config.force_relay) {
    // Straight to the relay's turn in Tick.
    punch_started = Clock::now() - std::chrono::seconds(int(kPunchSeconds) + 1);
    candidates.clear();
  }
  last_punch = {};
  last_heard = Clock::now();
}

void Client::State::SendPeerPacket(const std::vector<uint8_t>& bytes) {
  if (link == LinkState::kDirect) {
    SendPeerTo(peer, bytes);
  } else if (link == LinkState::kRelayed) {
    m::Relay relay;
    relay.session = link_session;
    relay.token = session != 0 ? host_token : guest_token;
    relay.payload = bytes;
    SendServer(m::Encode(relay));
  }
}

void Client::State::SendStreamSegments(bool resend) {
  if (link != LinkState::kDirect && link != LinkState::kRelayed) {
    return;
  }
  if (resend) {
    send_next = send_base;  // Go back: everything not acknowledged again.
  }
  const uint32_t end = send_base + uint32_t(send_buffer.size());
  while (send_next != end && send_next - send_base < kStreamWindow) {
    size_t offset = send_next - send_base;
    size_t size = std::min<size_t>(p::kMaxPayload, end - send_next);
    Writer w;
    auto header = PeerHeader(p::Type::kStream);
    w.Bytes(header.data(), header.size());
    w.U32(send_next);
    for (size_t i = 0; i < size; i++) {
      w.U8(send_buffer[offset + i]);
    }
    SendPeerPacket(w.bytes());
    send_next += uint32_t(size);
  }
  last_send_progress = Clock::now();
}

void Client::State::HandlePeer(const Endpoint& from, const uint8_t* data, size_t size,
                               bool relayed) {
  Reader r(data, size);
  if (r.U32() != p::kMagic || r.U8() != p::kVersion) {
    return;
  }
  const auto type = p::Type(r.U8());
  const uint64_t packet_session = r.U64();
  if (!r.ok()) {
    return;
  }

  // Pings are answered for anyone searching (quick match), when we host.
  if (type == p::Type::kPing) {
    if (session != 0 && packet_session == session && !relayed) {
      std::vector<uint8_t> pong(data, data + size);
      pong[5] = uint8_t(p::Type::kPong);
      SendPeerTo(from, pong);
    }
    return;
  }
  if (type == p::Type::kPong) {
    const uint64_t index = r.U64();
    const uint64_t sent = r.U64();
    if (r.ok() && search_status == Status::kPending && index < search_ping.size() &&
        search_results[index].session == packet_session) {
      double ping = double(Micros() - sent) / 1e6;
      if (search_ping[index] < 0 || ping < search_ping[index]) {
        search_ping[index] = ping;
      }
    }
    return;
  }

  if (link_session == 0 || packet_session != link_session || link == LinkState::kClosed ||
      link == LinkState::kNone) {
    return;
  }
  // Direct packets only from the other player's address once known.
  if (!relayed && link == LinkState::kDirect && !(from == peer) && type != p::Type::kPunch &&
      type != p::Type::kPunchAck) {
    return;
  }

  switch (type) {
    case p::Type::kPunch:
    case p::Type::kPunchAck: {
      if (relayed || config.force_relay) break;
      if (type == p::Type::kPunch) {
        Writer w;
        auto header = PeerHeader(p::Type::kPunchAck);
        w.Bytes(header.data(), header.size());
        w.U64(config.player_id);
        SendPeerTo(from, w.bytes());
      }
      if (link == LinkState::kPunching || link == LinkState::kRelayed) {
        const bool was_relayed = link == LinkState::kRelayed;
        peer = from;
        link = LinkState::kDirect;
        ITC_LOG_INFO("multiplayer: reached the other player directly at {}{}", from.ToString(),
                     was_relayed ? " (off the relay)" : "");
        SendStreamSegments(true);
      }
      break;
    }
    case p::Type::kDatagram: {
      size_t rest;
      const uint8_t* payload = r.Rest(&rest);
      if (datagrams.size() < kMaxDatagramsQueued) {
        datagrams.emplace_back(payload, payload + rest);
      }
      break;
    }
    case p::Type::kStream: {
      const uint32_t sequence = r.U32();
      size_t rest;
      const uint8_t* payload = r.Rest(&rest);
      if (!r.ok()) break;
      if (sequence == receive_next) {
        receive_buffer.insert(receive_buffer.end(), payload, payload + rest);
        receive_next += uint32_t(rest);
      }
      // Acknowledged whatever came (a repeat means our ack was lost).
      Writer w;
      auto header = PeerHeader(p::Type::kStreamAck);
      w.Bytes(header.data(), header.size());
      w.U32(receive_next);
      SendPeerPacket(w.bytes());
      break;
    }
    case p::Type::kStreamAck: {
      const uint32_t received = r.U32();
      if (!r.ok()) break;
      const uint32_t acked = received - send_base;
      if (acked > 0 && acked <= send_next - send_base) {
        send_buffer.erase(send_buffer.begin(), send_buffer.begin() + ptrdiff_t(acked));
        send_base = received;
        last_send_progress = Clock::now();
        SendStreamSegments(false);
      }
      break;
    }
    case p::Type::kBye:
      ITC_LOG_INFO("multiplayer: the other player closed the link");
      link = LinkState::kClosed;
      break;
    default:
      break;
  }
  last_heard = Clock::now();
}

}  // namespace net
