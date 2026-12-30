// What the server's text files share (names.h, bans.h).

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include "multiplayer/net/crypto.h"

namespace server {

namespace net = multiplayer::net;

constexpr size_t kKeyDigits = 2 * std::tuple_size_v<net::Key>;
std::string KeyText(const net::Key& key);  // lower case hex
std::optional<net::Key> ReadKey(std::string_view digits);

std::string Lower(std::string text);  // ASCII: names compare without case

// On the disk before it takes the old one's place, so a power cut leaves one
// or the other whole.
bool ReplaceFile(const std::filesystem::path& file, const std::string& text);

}  // namespace server
