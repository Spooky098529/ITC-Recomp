#include "server.h"

#include <algorithm>

#include "base/log.h"

namespace server {

namespace m = net::master;

namespace {

// Players who said nothing for this long are forgotten (they keep in touch
// every kKeepaliveSeconds).
constexpr int kPlayerTimeoutSeconds = 60;

double Seconds(std::chrono::steady_clock::duration d) {
  return std::chrono::duration<double>(d).count();
}

}  // namespace

Server::Server(Config config) : config_(std::move(config)), random_(std::random_device{}()) {}

bool Server::Start() {
  if (!socket_.Open(config_.port)) {
    ITC_LOG_ERROR("can't open UDP port {}: {}", config_.port, socket_.error());
    return false;
  }
  last_expire_ = Clock::now();
  ITC_LOG_INFO("{} listening on UDP port {} (relay {}, at most {} sessions, {} per address)",
               config_.name, socket_.LocalPort(), config_.relay ? "on" : "off",
               config_.max_sessions, config_.max_sessions_per_address);
  return true;
}

void Server::Poll(int timeout_ms) {
  socket_.Wait(timeout_ms);
  uint8_t buffer[2048];
  net::Endpoint from;
  for (int i = 0; i < 1024; i++) {
    size_t size = socket_.Receive(buffer, sizeof(buffer), &from);
    if (size == 0) {
      break;
    }
    Handle(from, buffer, size);
  }
  if (Seconds(Clock::now() - last_expire_) >= 1.0) {
    Expire();
    last_expire_ = Clock::now();
  }
}

void Server::Send(const net::Endpoint& to, const std::vector<uint8_t>& bytes) {
  socket_.Send(to, bytes.data(), bytes.size());
}

void Server::SendError(const net::Endpoint& to, uint32_t request, m::Type refused,
                       m::ErrorCode code) {
  m::Error e;
  e.request = request;
  e.refused = refused;
  e.code = code;
  Send(to, m::Encode(e));
}

bool Server::AllowRequest(const net::Endpoint& from) {
  const auto now = Clock::now();
  const double rate = config_.requests_per_second;
  Bucket& b = buckets_[from.AddressKey()];
  if (b.updated == Clock::time_point{}) {
    b.tokens = rate * 2;
  } else {
    b.tokens = std::min(rate * 2, b.tokens + Seconds(now - b.updated) * rate);
  }
  b.updated = now;
  if (b.tokens < 1) {
    return false;
  }
  b.tokens -= 1;
  return true;
}

uint64_t Server::NewId() {
  uint64_t id;
  do {
    id = random_();
  } while (id == 0);
  return id;
}

Server::Player* Server::Known(const net::Endpoint& from) {
  auto it = players_.find(from.Key());
  if (it == players_.end()) {
    return nullptr;
  }
  it->second.last_seen = Clock::now();
  return &it->second;
}

Server::Session* Server::OwnedSession(uint64_t session, uint64_t token) {
  auto it = sessions_.find(session);
  if (it == sessions_.end() || it->second.token != token) {
    return nullptr;
  }
  return &it->second;
}

int Server::OpenSlots(const Session& s) const {
  int total = s.settings.public_slots + s.settings.private_slots;
  int open = total - 1 - s.filled - int(s.reservations.size());
  return open > 0 ? open : 0;
}

void Server::Handle(const net::Endpoint& from, const uint8_t* data, size_t size) {
  net::Reader r(data, size);
  auto header = m::DecodeHeader(r);
  if (!header) {
    return;  // Not ours.
  }
  // Relayed packets have their own limit (per session, by bytes).
  if (header->type != m::Type::kRelay && !AllowRequest(from)) {
    return;
  }
  if (header->version != m::kVersion) {
    SendError(from, 0, header->type, m::ErrorCode::kVersion);
    return;
  }
  switch (header->type) {
    case m::Type::kHello: OnHello(from, r); break;
    case m::Type::kHost: OnHost(from, r); break;
    case m::Type::kHostUpdate: OnHostUpdate(from, r); break;
    case m::Type::kHostKeepalive: OnHostKeepalive(from, r); break;
    case m::Type::kHostClose: OnHostClose(from, r); break;
    case m::Type::kSearch: OnSearch(from, r); break;
    case m::Type::kJoin: OnJoin(from, r); break;
    case m::Type::kLeave: OnLeave(from, r); break;
    case m::Type::kRelay: OnRelay(from, r); break;
    case m::Type::kPing: {
      m::Ping ping;
      if (m::Decode(r, &ping)) {
        Known(from);
        Send(from, m::Encode(m::Type::kPong, ping));
      }
      break;
    }
    default:
      break;  // Messages only the server sends.
  }
}

void Server::OnHello(const net::Endpoint& from, net::Reader& r) {
  m::Hello hello;
  if (!m::Decode(r, &hello)) {
    SendError(from, 0, m::Type::kHello, m::ErrorCode::kBadMessage);
    return;
  }
  Player& p = players_[from.Key()];
  const bool known = p.id == hello.player_id && p.name == hello.player_name;
  p.id = hello.player_id;
  p.name = hello.player_name;
  p.last_seen = Clock::now();
  if (!known) {
    ITC_LOG_INFO("hello from {} at {} ({})", hello.player_name, from.ToString(), hello.build);
  }
  m::Welcome w;
  w.public_address = from;
  w.server_name = config_.name;
  w.relay_allowed = config_.relay;
  Send(from, m::Encode(w));
}

void Server::OnHost(const net::Endpoint& from, net::Reader& r) {
  m::Host host;
  if (!m::Decode(r, &host)) {
    SendError(from, 0, m::Type::kHost, m::ErrorCode::kBadMessage);
    return;
  }
  Player* player = Known(from);
  if (!player) {
    SendError(from, host.request, m::Type::kHost, m::ErrorCode::kNotAllowed);
    return;
  }
  // A host asking again (its answer lost) gets the session it has.
  for (auto& [id, s] : sessions_) {
    if (s.host == from) {
      s.settings = host.settings;
      s.host_lan = host.lan_address;
      s.last_keepalive = Clock::now();
      m::Hosted hosted{host.request, s.id, s.token};
      Send(from, m::Encode(hosted));
      return;
    }
  }
  if (int(sessions_.size()) >= config_.max_sessions) {
    SendError(from, host.request, m::Type::kHost, m::ErrorCode::kServerFull);
    return;
  }
  int from_address = 0;
  for (const auto& [id, s] : sessions_) {
    if (s.host.AddressKey() == from.AddressKey()) {
      from_address++;
    }
  }
  if (from_address >= config_.max_sessions_per_address) {
    SendError(from, host.request, m::Type::kHost, m::ErrorCode::kTooManySessions);
    return;
  }
  Session s;
  s.id = NewId();
  s.token = NewId();
  s.host = from;
  s.host_lan = host.lan_address;
  s.host_player_id = player->id;
  s.host_name = player->name;
  s.settings = host.settings;
  s.created = s.last_keepalive = Clock::now();
  sessions_[s.id] = s;
  ITC_LOG_INFO("session {:016x} hosted by {} at {} ({} slots)", s.id, s.host_name,
               from.ToString(), s.settings.public_slots + s.settings.private_slots);
  m::Hosted hosted{host.request, s.id, s.token};
  Send(from, m::Encode(hosted));
}

void Server::OnHostUpdate(const net::Endpoint& from, net::Reader& r) {
  m::HostUpdate update;
  if (!m::Decode(r, &update)) {
    SendError(from, 0, m::Type::kHostUpdate, m::ErrorCode::kBadMessage);
    return;
  }
  Session* s = OwnedSession(update.session, update.token);
  if (!s) {
    SendError(from, 0, m::Type::kHostUpdate, m::ErrorCode::kNoSession);
    return;
  }
  s->settings = update.settings;
  s->host = from;
  s->last_keepalive = Clock::now();
}

void Server::OnHostKeepalive(const net::Endpoint& from, net::Reader& r) {
  m::HostKeepalive keepalive;
  if (!m::Decode(r, &keepalive)) {
    return;
  }
  Session* s = OwnedSession(keepalive.session, keepalive.token);
  if (!s) {
    // The host learns its session is gone (expired, or the server restarted).
    SendError(from, 0, m::Type::kHostKeepalive, m::ErrorCode::kNoSession);
    return;
  }
  Known(from);
  // Players who arrived take the place of their reservations.
  int arrived = int(keepalive.filled) - int(s->filled);
  while (arrived-- > 0 && !s->reservations.empty()) {
    s->reservations.erase(s->reservations.begin());
  }
  s->filled = keepalive.filled;
  s->host = from;
  s->last_keepalive = Clock::now();
}

void Server::OnHostClose(const net::Endpoint& from, net::Reader& r) {
  m::SessionRef ref;
  if (!m::Decode(r, &ref)) {
    return;
  }
  Session* s = OwnedSession(ref.session, ref.token);
  if (!s) {
    return;
  }
  ITC_LOG_INFO("session {:016x} closed by its host", s->id);
  sessions_.erase(s->id);
}

void Server::OnSearch(const net::Endpoint& from, net::Reader& r) {
  m::Search search;
  if (!m::Decode(r, &search)) {
    SendError(from, 0, m::Type::kSearch, m::ErrorCode::kBadMessage);
    return;
  }
  Player* player = Known(from);
  if (!player) {
    SendError(from, search.request, m::Type::kSearch, m::ErrorCode::kNotAllowed);
    return;
  }
  // Those waiting longest first.
  std::vector<const Session*> found;
  for (const auto& [id, s] : sessions_) {
    if (s.host == from || OpenSlots(s) == 0 || !m::Matches(s.settings, search)) {
      continue;
    }
    found.push_back(&s);
  }
  std::sort(found.begin(), found.end(),
            [](const Session* a, const Session* b) { return a->created < b->created; });
  size_t limit = std::min<size_t>(search.max_results, m::kMaxResults);
  if (found.size() > limit) {
    found.resize(limit);
  }
  std::vector<m::SearchResult> results;
  for (const Session* s : found) {
    m::SearchResult result;
    result.session = s->id;
    result.host_player_id = s->host_player_id;
    result.host_name = s->host_name;
    result.host_public = s->host;
    result.host_lan = s->host_lan;
    result.open_slots = uint8_t(OpenSlots(*s));
    result.settings = s->settings;
    results.push_back(std::move(result));
    if (search.probe) {
      // The searcher's LAN address isn't known here: the host probes the
      // public one, and the searcher tries the host's LAN address itself.
      m::Probe probe;
      probe.session = s->id;
      probe.searcher_public = from;
      Send(s->host, m::Encode(probe));
    }
  }
  for (const auto& datagram : m::EncodeResults(search.request, results)) {
    Send(from, datagram);
  }
}

void Server::OnJoin(const net::Endpoint& from, net::Reader& r) {
  m::Join join;
  if (!m::Decode(r, &join)) {
    SendError(from, 0, m::Type::kJoin, m::ErrorCode::kBadMessage);
    return;
  }
  Player* player = Known(from);
  if (!player) {
    SendError(from, join.request, m::Type::kJoin, m::ErrorCode::kNotAllowed);
    return;
  }
  auto it = sessions_.find(join.session);
  if (it == sessions_.end()) {
    SendError(from, join.request, m::Type::kJoin, m::ErrorCode::kNoSession);
    return;
  }
  Session& s = it->second;
  if (s.host == from) {
    SendError(from, join.request, m::Type::kJoin, m::ErrorCode::kNotAllowed);
    return;
  }
  // The same guest asking again (its answer lost) gets the same answer.
  const bool again = s.has_guest && s.guest.address == from;
  if (!again) {
    if (OpenSlots(s) == 0) {
      SendError(from, join.request, m::Type::kJoin, m::ErrorCode::kSessionFull);
      return;
    }
    s.has_guest = true;
    s.guest.address = from;
    s.guest.lan = join.lan_address;
    s.guest.player_id = player->id;
    s.guest.token = NewId();
    s.guest.joined = Clock::now();
    s.reservations.push_back(Clock::now());
    s.to_guest = s.to_host = {};
    ITC_LOG_INFO("{} at {} joins session {:016x} ({})", player->name, from.ToString(), s.id,
                 s.host_name);
  }
  m::Joined joined;
  joined.request = join.request;
  joined.session = s.id;
  joined.token = s.guest.token;
  joined.host_player_id = s.host_player_id;
  joined.host_name = s.host_name;
  joined.host_public = s.host;
  joined.host_lan = s.host_lan;
  joined.settings = s.settings;
  Send(from, m::Encode(joined));
  // The host, told who's coming, starts sending to the guest's address too:
  // both routers then let the other's packets in (hole punching).
  m::Introduce introduce;
  introduce.session = s.id;
  introduce.guest_player_id = player->id;
  introduce.guest_name = player->name;
  introduce.guest_public = from;
  introduce.guest_lan = join.lan_address;
  Send(s.host, m::Encode(introduce));
}

void Server::OnLeave(const net::Endpoint& from, net::Reader& r) {
  m::SessionRef ref;
  if (!m::Decode(r, &ref)) {
    return;
  }
  auto it = sessions_.find(ref.session);
  if (it == sessions_.end()) {
    return;
  }
  Session& s = it->second;
  if (!s.has_guest || s.guest.token != ref.token) {
    return;
  }
  ITC_LOG_INFO("guest at {} left session {:016x}", from.ToString(), s.id);
  s.has_guest = false;
  if (!s.reservations.empty()) {
    s.reservations.erase(s.reservations.begin());
  }
}

void Server::OnRelay(const net::Endpoint& from, net::Reader& r) {
  m::Relay relay;
  if (!m::Decode(r, &relay)) {
    return;
  }
  if (!config_.relay) {
    if (AllowRequest(from)) {
      SendError(from, 0, m::Type::kRelay, m::ErrorCode::kRelayOff);
    }
    return;
  }
  auto it = sessions_.find(relay.session);
  if (it == sessions_.end()) {
    if (AllowRequest(from)) {
      SendError(from, 0, m::Type::kRelay, m::ErrorCode::kNoSession);
    }
    return;
  }
  Session& s = it->second;
  net::Endpoint to;
  Allowance* allowance;
  if (relay.token == s.token) {
    s.host = from;  // The host's router may have changed its port.
    if (!s.has_guest) {
      return;
    }
    to = s.guest.address;
    allowance = &s.to_guest;
  } else if (s.has_guest && relay.token == s.guest.token) {
    s.guest.address = from;
    to = s.host;
    allowance = &s.to_host;
  } else {
    if (AllowRequest(from)) {
      SendError(from, 0, m::Type::kRelay, m::ErrorCode::kNotAllowed);
    }
    return;
  }
  const auto now = Clock::now();
  const double rate = config_.relay_bytes_per_second;
  if (allowance->updated == Clock::time_point{}) {
    allowance->bytes = rate * 2;
  } else {
    allowance->bytes = std::min(rate * 2, allowance->bytes + Seconds(now - allowance->updated) * rate);
  }
  allowance->updated = now;
  if (allowance->bytes < double(relay.payload.size())) {
    return;
  }
  allowance->bytes -= double(relay.payload.size());
  m::Relayed relayed;
  relayed.session = s.id;
  relayed.payload = std::move(relay.payload);
  Send(to, m::Encode(relayed));
}

void Server::Expire() {
  const auto now = Clock::now();
  for (auto it = sessions_.begin(); it != sessions_.end();) {
    Session& s = it->second;
    if (Seconds(now - s.last_keepalive) > m::kSessionTimeoutSeconds) {
      ITC_LOG_INFO("session {:016x} ({}) timed out", s.id, s.host_name);
      it = sessions_.erase(it);
      continue;
    }
    std::erase_if(s.reservations, [&](Clock::time_point t) {
      return Seconds(now - t) > m::kReservationSeconds;
    });
    ++it;
  }
  std::erase_if(players_, [&](const auto& entry) {
    return Seconds(now - entry.second.last_seen) > kPlayerTimeoutSeconds;
  });
  std::erase_if(buckets_, [&](const auto& entry) {
    return Seconds(now - entry.second.updated) > 10;
  });
}

}  // namespace server
