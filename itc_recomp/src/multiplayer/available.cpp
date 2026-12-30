// Multiplayer's settings, and whether they're good enough to offer it.

#include <charconv>
#include <string>
#include <string_view>

#include "base/flags.h"
#include "base/log.h"
#if defined(ITC_MODDING_ENABLED)
#include "mods/loader.h"
#endif
#include "multiplayer/client.h"
#include "multiplayer/player_flags.h"

ITC_FLAG_STRING(multiplayer_server, "", "ITC",
                "The multiplayer server's address: a host name or an IPv4 address, with \":port\" "
                "after it if the server isn't on the usual port, 21006. Empty: no multiplayer, and the "
                "main menu's Multiplayer item is grayed out (src/multiplayer/available.cpp)");
ITC_FLAG_STRING(player_name, "", "ITC",
                "The name other players see: 1 to 15 plain characters (ASCII), no space at either "
                "end. Without one the main menu's Multiplayer item is grayed out");
ITC_FLAG_STRING(player_flag, "", "ITC",
                "The flag beside the player's name in multiplayer: a country's two letters (\"US\"), "
                "of those the game has a picture for (src/multiplayer/player_flags.h). Empty: a globe");

namespace multiplayer {

uint32_t PlayerRegion() {
  static const uint32_t region = [] {
    for (const PlayerFlag& flag : kPlayerFlags) {
      if (ITC_FLAG(player_flag) == flag.code) {
        return uint32_t(flag.region);
      }
    }
    ITC_LOG_WARN("multiplayer: player_flag \"{}\" isn't one the game has", ITC_FLAG(player_flag));
    return uint32_t(0);
  }();
  return region;
}

namespace {

// As net::Resolve reads it, without asking for the host's address.
bool GoodServer(std::string_view text) {
  for (const char c : text) {
    if (c <= ' ' || c > '~' || c == '/') {
      return false;
    }
  }
  const size_t colon = text.rfind(':');
  if (colon == std::string_view::npos) {
    return !text.empty();
  }
  uint16_t port = 0;
  const char* const end = text.data() + text.size();
  const auto [stop, error] = std::from_chars(text.data() + colon + 1, end, port);
  return colon != 0 && error == std::errc() && stop == end && port != 0;
}

// Why not, or null.
const char* Missing() {
  if (ITC_FLAG(multiplayer_server).empty()) {
    return "multiplayer_server isn't set in itc.toml";
  }
  if (!GoodServer(ITC_FLAG(multiplayer_server))) {
    return "multiplayer_server isn't an address (\"host\" or \"host:port\")";
  }
  if (ITC_FLAG(player_name).empty()) {
    return "player_name isn't set in itc.toml";
  }
  if (!net::GoodName(ITC_FLAG(player_name))) {
    return "player_name must be 1 to 15 plain characters, with no space at either end";
  }
#if defined(ITC_MODDING_ENABLED)
  if (mods::AnyLoaded()) {
    return "mods are loaded";
  }
#endif
  return nullptr;
}

}  // namespace

bool Available() {
  // The settings and the mods don't change while the game runs.
  static const bool available = [] {
    const char* const missing = Missing();
    if (missing) {
      ITC_LOG_INFO("multiplayer: off, {}", missing);
    } else {
      ITC_LOG_INFO("multiplayer: can be chosen, server {}", ITC_FLAG(multiplayer_server));
    }
    return missing == nullptr;
  }();
  return available;
}

}  // namespace multiplayer
