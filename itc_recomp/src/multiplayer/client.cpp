#include "multiplayer/client.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <memory>
#include <mutex>
#include <system_error>
#include <thread>
#include <utility>

#include "base/flags.h"
#include "base/log.h"
#include "helpers/executable.h"
#include "multiplayer/connection.h"

ITC_FLAG_DECLARE(std::string, multiplayer_server);  // available.cpp
ITC_FLAG_DECLARE(std::string, player_name);
ITC_FLAG_STRING(multiplayer_key_file, "multiplayer.key", "ITC",
                "Testing: the player's key file, from the executable's folder. Two games on one "
                "PC need one each: the server takes a key once");
ITC_FLAG_INT32(multiplayer_fake_delay, 0, "ITC",
               "Testing: milliseconds added to each multiplayer packet, each way");
ITC_FLAG_INT32(multiplayer_fake_jitter, 0, "ITC",
               "Testing: up to this many milliseconds more, different for each packet");
ITC_FLAG_INT32(multiplayer_fake_loss, 0, "ITC",
               "Testing: percent of the multiplayer packets lost, each way");
ITC_FLAG_BOOL(multiplayer_online_at_start, false, "ITC",
              "Testing: log in to multiplayer_server as the game starts, without the menu");

namespace multiplayer {

namespace {

// The game's thread uses all this; the window's thread only Shutdown.
std::mutex g_mutex;
std::unique_ptr<Connection> g_connection;  // null when off
std::unique_ptr<Connection> g_leaving;     // the last one, telling the server
bool g_shut_down = false;

Connection::Settings ReadSettings() {
  Connection::Settings settings;
  settings.server = ITC_FLAG(multiplayer_server);
  settings.usual_port = kUsualPort;
  settings.name = ITC_FLAG(player_name);
  std::error_code error;  // an empty path then: the current folder
  settings.key_file = helpers::ExecutableFolder(error) / ITC_FLAG(multiplayer_key_file);
  const auto milliseconds = [](int32_t value) {
    return net::Micros(std::clamp(value, 0, 5'000)) * 1'000;
  };
  settings.bad_network.delay = milliseconds(ITC_FLAG(multiplayer_fake_delay));
  settings.bad_network.jitter = milliseconds(ITC_FLAG(multiplayer_fake_jitter));
  settings.bad_network.loss = double(std::clamp(ITC_FLAG(multiplayer_fake_loss), 0, 100)) / 100;
  settings.log = [](const std::string& text) { ITC_LOG_INFO("multiplayer: {}", text); };
  if (settings.bad_network.on()) {
    ITC_LOG_INFO("multiplayer: a made-up bad network is on (multiplayer_fake_*)");
  }
  return settings;
}

void StartLeaving() {
  if (g_connection) {
    g_connection->Leave();
    g_leaving = std::move(g_connection);
  }
}

}  // namespace

void GoOnline() {
  const std::lock_guard lock(g_mutex);
  if (g_shut_down || (g_connection && g_connection->state() != Online::kFailed)) {
    return;
  }
  g_connection = std::make_unique<Connection>(ReadSettings());
}

void GoOffline() {
  const std::lock_guard lock(g_mutex);
  if (g_connection) {
    ITC_LOG_INFO("multiplayer: going offline");
    StartLeaving();
  }
}

void Shutdown() {
  const std::lock_guard lock(g_mutex);
  g_shut_down = true;
  StartLeaving();
  for (int i = 0; g_leaving && !g_leaving->Left() && i < 60; i++) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    g_leaving->Update();
  }
}

Online State() {
  const std::lock_guard lock(g_mutex);
  return g_connection ? g_connection->state() : Online::kOff;
}

Failure WhyFailed() {
  const std::lock_guard lock(g_mutex);
  return g_connection ? g_connection->failure() : Failure::kNone;
}

void Update() {
  if (static bool first = true; std::exchange(first, false) &&
                                ITC_FLAG(multiplayer_online_at_start)) {
    GoOnline();
  }
  const std::lock_guard lock(g_mutex);
  if (g_leaving) {
    g_leaving->Update();
    if (g_leaving->Left()) {
      g_leaving.reset();
    }
  }
  if (g_connection) {
    g_connection->Update();
  }
}

uint64_t PlayerId() {
  const std::lock_guard lock(g_mutex);
  return g_connection ? g_connection->player() : 0;
}

const std::string& PlayerName() { return ITC_FLAG(player_name); }

net::Micros ServerNow() {
  const std::lock_guard lock(g_mutex);
  return g_connection ? g_connection->ServerNow() : 0;
}

net::Micros RoundTrip() {
  const std::lock_guard lock(g_mutex);
  return g_connection ? g_connection->RoundTrip() : 0;
}

std::optional<Event> NextEvent() {
  const std::lock_guard lock(g_mutex);
  return g_connection ? g_connection->NextEvent() : std::nullopt;
}

bool SendBytes(const net::Bytes& message, bool reliable) {
  const std::lock_guard lock(g_mutex);
  return g_connection && g_connection->SendBytes(message, reliable);
}

}  // namespace multiplayer
