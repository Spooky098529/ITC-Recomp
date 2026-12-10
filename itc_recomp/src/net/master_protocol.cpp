#include "net/master_protocol.h"

namespace net::master {

const char* ErrorText(ErrorCode code) {
  switch (code) {
    case ErrorCode::kNone: return "no error";
    case ErrorCode::kVersion: return "different protocol version";
    case ErrorCode::kNoSession: return "no such session";
    case ErrorCode::kSessionFull: return "session full";
    case ErrorCode::kNotAllowed: return "not allowed";
    case ErrorCode::kServerFull: return "server full";
    case ErrorCode::kTooManySessions: return "too many sessions from this address";
    case ErrorCode::kBadMessage: return "bad message";
    case ErrorCode::kRelayOff: return "relay off";
  }
  return "unknown error";
}

namespace {

Writer Start(Type type) {
  Writer w;
  w.U32(kMagic);
  w.U8(kVersion);
  w.U8(uint8_t(type));
  w.U16(0);
  return w;
}

void WriteSettings(Writer& w, const SessionSettings& s) {
  w.U8(s.public_slots);
  w.U8(s.private_slots);
  w.U32(s.flags);
  size_t contexts = s.contexts.size() < kMaxContexts ? s.contexts.size() : kMaxContexts;
  w.U8(uint8_t(contexts));
  for (size_t i = 0; i < contexts; i++) {
    w.U32(s.contexts[i].id);
    w.U32(s.contexts[i].value);
  }
  size_t properties = s.properties.size() < kMaxProperties ? s.properties.size() : kMaxProperties;
  w.U8(uint8_t(properties));
  for (size_t i = 0; i < properties; i++) {
    w.U32(s.properties[i].id);
    w.U64(s.properties[i].value);
  }
}

bool ReadSettings(Reader& r, SessionSettings* s) {
  s->public_slots = r.U8();
  s->private_slots = r.U8();
  s->flags = r.U32();
  size_t contexts = r.U8();
  if (contexts > kMaxContexts) return false;
  s->contexts.resize(contexts);
  for (auto& c : s->contexts) {
    c.id = r.U32();
    c.value = r.U32();
  }
  size_t properties = r.U8();
  if (properties > kMaxProperties) return false;
  s->properties.resize(properties);
  for (auto& p : s->properties) {
    p.id = r.U32();
    p.value = r.U64();
  }
  return r.ok();
}

void WriteResult(Writer& w, const SearchResult& m) {
  w.U64(m.session);
  w.U64(m.host_player_id);
  w.String(m.host_name);
  w.Address(m.host_public);
  w.Address(m.host_lan);
  w.U8(m.open_slots);
  WriteSettings(w, m.settings);
}

bool ReadResult(Reader& r, SearchResult* m) {
  m->session = r.U64();
  m->host_player_id = r.U64();
  m->host_name = r.String();
  m->host_public = r.Address();
  m->host_lan = r.Address();
  m->open_slots = r.U8();
  return ReadSettings(r, &m->settings);
}

void WritePayload(Writer& w, const std::vector<uint8_t>& payload) {
  w.U16(uint16_t(payload.size()));
  w.Bytes(payload.data(), payload.size());
}

bool ReadPayload(Reader& r, std::vector<uint8_t>* payload) {
  size_t size = r.U16();
  if (size > kMaxMessage) return false;
  payload->resize(size);
  return r.Bytes(payload->data(), size);
}

}  // namespace

std::vector<uint8_t> Encode(const Hello& m) {
  Writer w = Start(Type::kHello);
  w.U64(m.player_id);
  w.String(m.player_name);
  w.String(m.build);
  return w.bytes();
}

std::vector<uint8_t> Encode(const Welcome& m) {
  Writer w = Start(Type::kWelcome);
  w.Address(m.public_address);
  w.String(m.server_name);
  w.U8(m.relay_allowed ? 1 : 0);
  return w.bytes();
}

std::vector<uint8_t> Encode(const Host& m) {
  Writer w = Start(Type::kHost);
  w.U32(m.request);
  w.Address(m.lan_address);
  WriteSettings(w, m.settings);
  return w.bytes();
}

std::vector<uint8_t> Encode(const Hosted& m) {
  Writer w = Start(Type::kHosted);
  w.U32(m.request);
  w.U64(m.session);
  w.U64(m.token);
  return w.bytes();
}

std::vector<uint8_t> Encode(const HostUpdate& m) {
  Writer w = Start(Type::kHostUpdate);
  w.U64(m.session);
  w.U64(m.token);
  WriteSettings(w, m.settings);
  return w.bytes();
}

std::vector<uint8_t> Encode(const HostKeepalive& m) {
  Writer w = Start(Type::kHostKeepalive);
  w.U64(m.session);
  w.U64(m.token);
  w.U8(m.filled);
  return w.bytes();
}

std::vector<uint8_t> Encode(Type type, const SessionRef& m) {
  Writer w = Start(type);
  w.U64(m.session);
  w.U64(m.token);
  return w.bytes();
}

std::vector<uint8_t> Encode(const Search& m) {
  Writer w = Start(Type::kSearch);
  w.U32(m.request);
  w.U8(m.max_results);
  w.U8(m.probe ? 1 : 0);
  size_t contexts = m.context_filters.size() < kMaxFilters ? m.context_filters.size() : kMaxFilters;
  w.U8(uint8_t(contexts));
  for (size_t i = 0; i < contexts; i++) {
    w.U32(m.context_filters[i].id);
    w.U32(m.context_filters[i].value);
  }
  size_t properties =
      m.property_filters.size() < kMaxFilters ? m.property_filters.size() : kMaxFilters;
  w.U8(uint8_t(properties));
  for (size_t i = 0; i < properties; i++) {
    w.U32(m.property_filters[i].id);
    w.U64(m.property_filters[i].value);
  }
  return w.bytes();
}

size_t EncodedSize(const SearchResult& r) {
  Writer w;
  WriteResult(w, r);
  return w.size();
}

std::vector<uint8_t> Encode(const Results& m) {
  Writer w = Start(Type::kResults);
  w.U32(m.request);
  w.U8(m.part);
  w.U8(m.parts);
  w.U8(uint8_t(m.results.size()));
  for (const auto& result : m.results) {
    WriteResult(w, result);
  }
  return w.bytes();
}

std::vector<std::vector<uint8_t>> EncodeResults(uint32_t request,
                                                const std::vector<SearchResult>& results) {
  // The header (8), request (4), part, parts and count (3).
  constexpr size_t kFixed = 15;
  std::vector<Results> parts;
  parts.push_back({request, 0, 1, {}});
  size_t used = kFixed;
  for (const auto& result : results) {
    size_t size = EncodedSize(result);
    if (used + size > kMaxMessage && !parts.back().results.empty()) {
      parts.push_back({request, 0, 1, {}});
      used = kFixed;
    }
    parts.back().results.push_back(result);
    used += size;
  }
  std::vector<std::vector<uint8_t>> out;
  for (size_t i = 0; i < parts.size(); i++) {
    parts[i].part = uint8_t(i);
    parts[i].parts = uint8_t(parts.size());
    out.push_back(Encode(parts[i]));
  }
  return out;
}

std::vector<uint8_t> Encode(const Join& m) {
  Writer w = Start(Type::kJoin);
  w.U32(m.request);
  w.U64(m.session);
  w.Address(m.lan_address);
  return w.bytes();
}

std::vector<uint8_t> Encode(const Joined& m) {
  Writer w = Start(Type::kJoined);
  w.U32(m.request);
  w.U64(m.session);
  w.U64(m.token);
  w.U64(m.host_player_id);
  w.String(m.host_name);
  w.Address(m.host_public);
  w.Address(m.host_lan);
  WriteSettings(w, m.settings);
  return w.bytes();
}

std::vector<uint8_t> Encode(const Introduce& m) {
  Writer w = Start(Type::kIntroduce);
  w.U64(m.session);
  w.U64(m.guest_player_id);
  w.String(m.guest_name);
  w.Address(m.guest_public);
  w.Address(m.guest_lan);
  return w.bytes();
}

std::vector<uint8_t> Encode(const Probe& m) {
  Writer w = Start(Type::kProbe);
  w.U64(m.session);
  w.Address(m.searcher_public);
  w.Address(m.searcher_lan);
  return w.bytes();
}

std::vector<uint8_t> Encode(const Relay& m) {
  Writer w = Start(Type::kRelay);
  w.U64(m.session);
  w.U64(m.token);
  WritePayload(w, m.payload);
  return w.bytes();
}

std::vector<uint8_t> Encode(const Relayed& m) {
  Writer w = Start(Type::kRelayed);
  w.U64(m.session);
  WritePayload(w, m.payload);
  return w.bytes();
}

std::vector<uint8_t> Encode(Type type, const Ping& m) {
  Writer w = Start(type);
  w.U64(m.nonce);
  return w.bytes();
}

std::vector<uint8_t> Encode(const Error& m) {
  Writer w = Start(Type::kError);
  w.U32(m.request);
  w.U8(uint8_t(m.refused));
  w.U8(uint8_t(m.code));
  return w.bytes();
}

std::optional<Header> DecodeHeader(Reader& r) {
  if (r.U32() != kMagic) return std::nullopt;
  Header h;
  h.version = r.U8();
  h.type = Type(r.U8());
  r.U16();
  if (!r.ok()) return std::nullopt;
  return h;
}

bool Decode(Reader& r, Hello* m) {
  m->player_id = r.U64();
  m->player_name = r.String();
  m->build = r.String();
  return r.ok();
}

bool Decode(Reader& r, Welcome* m) {
  m->public_address = r.Address();
  m->server_name = r.String();
  m->relay_allowed = r.U8() != 0;
  return r.ok();
}

bool Decode(Reader& r, Host* m) {
  m->request = r.U32();
  m->lan_address = r.Address();
  return ReadSettings(r, &m->settings);
}

bool Decode(Reader& r, Hosted* m) {
  m->request = r.U32();
  m->session = r.U64();
  m->token = r.U64();
  return r.ok();
}

bool Decode(Reader& r, HostUpdate* m) {
  m->session = r.U64();
  m->token = r.U64();
  return ReadSettings(r, &m->settings);
}

bool Decode(Reader& r, HostKeepalive* m) {
  m->session = r.U64();
  m->token = r.U64();
  m->filled = r.U8();
  return r.ok();
}

bool Decode(Reader& r, SessionRef* m) {
  m->session = r.U64();
  m->token = r.U64();
  return r.ok();
}

bool Decode(Reader& r, Search* m) {
  m->request = r.U32();
  m->max_results = r.U8();
  m->probe = r.U8() != 0;
  size_t contexts = r.U8();
  if (contexts > kMaxFilters) return false;
  m->context_filters.resize(contexts);
  for (auto& c : m->context_filters) {
    c.id = r.U32();
    c.value = r.U32();
  }
  size_t properties = r.U8();
  if (properties > kMaxFilters) return false;
  m->property_filters.resize(properties);
  for (auto& p : m->property_filters) {
    p.id = r.U32();
    p.value = r.U64();
  }
  return r.ok();
}

bool Decode(Reader& r, Results* m) {
  m->request = r.U32();
  m->part = r.U8();
  m->parts = r.U8();
  size_t count = r.U8();
  if (count > kMaxResults) return false;
  m->results.resize(count);
  for (auto& result : m->results) {
    if (!ReadResult(r, &result)) return false;
  }
  return r.ok();
}

bool Decode(Reader& r, Join* m) {
  m->request = r.U32();
  m->session = r.U64();
  m->lan_address = r.Address();
  return r.ok();
}

bool Decode(Reader& r, Joined* m) {
  m->request = r.U32();
  m->session = r.U64();
  m->token = r.U64();
  m->host_player_id = r.U64();
  m->host_name = r.String();
  m->host_public = r.Address();
  m->host_lan = r.Address();
  return ReadSettings(r, &m->settings);
}

bool Decode(Reader& r, Introduce* m) {
  m->session = r.U64();
  m->guest_player_id = r.U64();
  m->guest_name = r.String();
  m->guest_public = r.Address();
  m->guest_lan = r.Address();
  return r.ok();
}

bool Decode(Reader& r, Probe* m) {
  m->session = r.U64();
  m->searcher_public = r.Address();
  m->searcher_lan = r.Address();
  return r.ok();
}

bool Decode(Reader& r, Relay* m) {
  m->session = r.U64();
  m->token = r.U64();
  return ReadPayload(r, &m->payload) && r.ok();
}

bool Decode(Reader& r, Relayed* m) {
  m->session = r.U64();
  return ReadPayload(r, &m->payload) && r.ok();
}

bool Decode(Reader& r, Ping* m) {
  m->nonce = r.U64();
  return r.ok();
}

bool Decode(Reader& r, Error* m) {
  m->request = r.U32();
  m->refused = Type(r.U8());
  m->code = ErrorCode(r.U8());
  return r.ok();
}

bool Matches(const SessionSettings& settings, const Search& search) {
  for (const auto& filter : search.context_filters) {
    bool found = false;
    for (const auto& c : settings.contexts) {
      if (c.id == filter.id) {
        found = c.value == filter.value;
        break;
      }
    }
    if (!found) return false;
  }
  for (const auto& filter : search.property_filters) {
    bool found = false;
    for (const auto& p : settings.properties) {
      if (p.id == filter.id) {
        found = p.value == filter.value;
        break;
      }
    }
    if (!found) return false;
  }
  return true;
}

}  // namespace net::master
