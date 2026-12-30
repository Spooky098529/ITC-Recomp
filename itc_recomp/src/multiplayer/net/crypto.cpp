#include "multiplayer/net/crypto.h"

#include <cstdio>
#include <fstream>
#include <system_error>

#include <monocypher.h>

#ifdef _WIN32
#include <windows.h>
// RtlGenRandom, by its exported name: there since Windows XP (BCryptGenRandom isn't).
extern "C" BOOLEAN NTAPI SystemFunction036(PVOID buffer, ULONG bytes);
#else
#include <fcntl.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
#endif

namespace multiplayer::net {

namespace {

constexpr char kKeyFileHeader[] = "itc multiplayer key 1\n";
constexpr size_t kHeaderBytes = sizeof kKeyFileHeader - 1;

// The seed as a new file only this user can read. False when it can't be
// written whole (nothing is left behind), or a file is there already.
bool SaveSeed(const std::filesystem::path& file, const Key& seed) {
#ifdef _WIN32
  const HANDLE handle = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
  if (handle == INVALID_HANDLE_VALUE) {
    return false;
  }
  DWORD header = 0;
  DWORD body = 0;
  bool ok = WriteFile(handle, kKeyFileHeader, DWORD(kHeaderBytes), &header, nullptr) &&
            WriteFile(handle, seed.data(), DWORD(seed.size()), &body, nullptr) &&
            header == kHeaderBytes && body == seed.size();
  ok = CloseHandle(handle) && ok;
#else
  const int handle = open(file.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
  if (handle < 0) {
    return false;
  }
  bool ok = write(handle, kKeyFileHeader, kHeaderBytes) == ssize_t(kHeaderBytes) &&
            write(handle, seed.data(), seed.size()) == ssize_t(seed.size());
  ok = close(handle) == 0 && ok;
#endif
  if (!ok) {
    std::error_code ignored;
    std::filesystem::remove(file, ignored);
  }
  return ok;
}

void NonceOf(uint64_t number, uint8_t (&nonce)[24]) {
  std::memset(nonce, 0, sizeof nonce);
  for (int i = 0; i < 8; i++) {
    nonce[i] = uint8_t(number >> (8 * i));
  }
}

}  // namespace

bool RandomBytes(std::span<uint8_t> out) {
#ifdef _WIN32
  return SystemFunction036(out.data(), ULONG(out.size())) != FALSE;
#else
  size_t at = 0;
  while (at < out.size()) {
    const ssize_t got = getrandom(out.data() + at, out.size() - at, 0);
    if (got < 0) {
      if (errno == EINTR) {
        continue;
      }
      return false;
    }
    at += size_t(got);
  }
  return true;
#endif
}

Hash HashOf(std::initializer_list<ByteView> parts, ByteView key) {
  crypto_blake2b_ctx context;
  crypto_blake2b_keyed_init(&context, 32, key.data(), key.size());
  for (const ByteView part : parts) {
    crypto_blake2b_update(&context, part.data(), part.size());
  }
  Hash hash;
  crypto_blake2b_final(&context, hash.data());
  return hash;
}

bool Same(const Hash& a, const Hash& b) { return crypto_verify32(a.data(), b.data()) == 0; }

Identity::Identity(const Key& seed) {
  Key copy = seed;  // wiped by the call
  crypto_eddsa_key_pair(secret_.data(), public_.data(), copy.data());
}

std::optional<Identity> Identity::Make() {
  Key seed;
  if (!RandomBytes(seed)) {
    return std::nullopt;
  }
  return Identity(seed);
}

std::optional<Identity> Identity::LoadOrMake(const std::filesystem::path& file) {
  std::error_code error;
  const bool there = std::filesystem::exists(file, error);
  if (error) {
    return std::nullopt;
  }
  if (!there) {
    Key seed;
    if (!RandomBytes(seed) || !SaveSeed(file, seed)) {
      return std::nullopt;
    }
    return Identity(seed);
  }
  std::ifstream in(file, std::ios::binary);
  char header[kHeaderBytes];
  Key seed;
  if (!in.read(header, kHeaderBytes) ||
      std::memcmp(header, kKeyFileHeader, kHeaderBytes) != 0 ||
      !in.read(reinterpret_cast<char*>(seed.data()), std::streamsize(seed.size())) ||
      in.peek() != std::ifstream::traits_type::eof()) {
    return std::nullopt;
  }
  return Identity(seed);
}

Signature Identity::Sign(ByteView message) const {
  Signature signature;
  crypto_eddsa_sign(signature.data(), secret_.data(), message.data(), message.size());
  return signature;
}

bool SignatureHolds(const Signature& signature, const Key& public_key, ByteView message) {
  return crypto_eddsa_check(signature.data(), public_key.data(), message.data(),
                            message.size()) == 0;
}

uint64_t PlayerId(const Key& public_key) {
  const Hash hash = HashOf({public_key});
  uint64_t id = 0;
  for (int i = 0; i < 8; i++) {
    id |= uint64_t(hash[size_t(i)]) << (8 * i);
  }
  return id == 0 ? 1 : id;
}

std::optional<Exchange> Exchange::Make() {
  Exchange exchange;
  if (!RandomBytes(exchange.secret)) {
    return std::nullopt;
  }
  crypto_x25519_public_key(exchange.open.data(), exchange.secret.data());
  return exchange;
}

std::optional<SessionKeys> Agree(const Exchange& mine, const Key& client_open,
                                 const Key& server_open, bool server) {
  Key shared;
  crypto_x25519(shared.data(), mine.secret.data(),
                server ? client_open.data() : server_open.data());
  if (crypto_verify32(shared.data(), Key{}.data()) == 0) {
    return std::nullopt;
  }
  const auto derive = [&](const char* use) {
    return HashOf({client_open, server_open,
                   ByteView(reinterpret_cast<const uint8_t*>(use), std::strlen(use))},
                  shared);
  };
  const SessionKeys keys{derive("to server"), derive("to client"), derive("transcript")};
  crypto_wipe(shared.data(), shared.size());
  return keys;
}

void Seal(const Key& key, uint64_t number, ByteView clear, ByteView plain, Bytes& out) {
  uint8_t nonce[24];
  NonceOf(number, nonce);
  const size_t at = out.size();
  out.resize(at + kSealBytes + plain.size());
  crypto_aead_lock(out.data() + at + kSealBytes, out.data() + at, key.data(), nonce,
                   clear.data(), clear.size(), plain.data(), plain.size());
}

bool Open(const Key& key, uint64_t number, ByteView clear, ByteView sealed, Bytes& plain) {
  if (sealed.size() < kSealBytes) {
    return false;
  }
  uint8_t nonce[24];
  NonceOf(number, nonce);
  plain.resize(sealed.size() - kSealBytes);
  return crypto_aead_unlock(plain.data(), sealed.data(), key.data(), nonce, clear.data(),
                            clear.size(), sealed.data() + kSealBytes, plain.size()) == 0;
}

}  // namespace multiplayer::net
