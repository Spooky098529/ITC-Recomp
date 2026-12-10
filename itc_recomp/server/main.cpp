// itc-server: the master server players' games use to find each other
// (docs/multiplayer.md). Settings come from the command line, then from
// itc-server.toml next to the executable:
//
//   itc-server --port=28800 --server_name="My server" --relay=true
//
// It logs to standard output.

#include <atomic>
#include <csignal>
#include <filesystem>

#include "base/flags.h"
#include "base/log.h"
#include "server.h"

#ifdef _WIN32
#include <windows.h>
#endif

ITC_FLAG_INT32(port, 28800, "Server", "The UDP port the server listens on.");
ITC_FLAG_STRING(server_name, "itc-server", "Server", "The server's name, sent to players.");
ITC_FLAG_BOOL(relay, true, "Server",
              "Relay packets between two players who can't reach each other directly.");
ITC_FLAG_INT32(relay_kbytes_per_second, 64, "Server",
               "The most a relayed session may send each way, in KB a second.");
ITC_FLAG_INT32(max_sessions, 1024, "Server", "The most sessions the server keeps at once.");
ITC_FLAG_INT32(max_sessions_per_address, 4, "Server",
               "The most sessions players at one IP address may host at once.");
ITC_FLAG_INT32(requests_per_second, 50, "Server",
               "The most requests the server answers from one IP address a second.");
ITC_FLAG_STRING(log_level, "info", "Server", "debug, info, warn, error or off.");

namespace {

std::atomic<bool> g_stop{false};

#ifdef _WIN32
BOOL WINAPI OnConsoleEvent(DWORD) {
  g_stop = true;
  return TRUE;
}
#else
void OnSignal(int) { g_stop = true; }
#endif

}  // namespace

int main(int argc, char** argv) {
  std::vector<std::string> rest = base::flags::ParseCommandLine(argc, argv);
  std::filesystem::path dir = std::filesystem::path(argv[0]).parent_path();
  base::flags::LoadConfig(dir / "itc-server.toml");
  base::StartLogFile("-", ITC_FLAG(log_level));
  base::flags::WarnAboutProblems();
  for (const std::string& arg : rest) {
    ITC_LOG_WARN("ignored: {}", arg);
  }

  server::Config config;
  if (ITC_FLAG(port) < 0 || ITC_FLAG(port) > 65535) {
    ITC_LOG_ERROR("port {} isn't a UDP port", ITC_FLAG(port));
    return 1;
  }
  config.port = uint16_t(ITC_FLAG(port));
  config.name = ITC_FLAG(server_name);
  config.relay = ITC_FLAG(relay);
  config.relay_bytes_per_second = ITC_FLAG(relay_kbytes_per_second) * 1024;
  config.max_sessions = ITC_FLAG(max_sessions);
  config.max_sessions_per_address = ITC_FLAG(max_sessions_per_address);
  config.requests_per_second = ITC_FLAG(requests_per_second);

  server::Server server(config);
  if (!server.Start()) {
    return 1;
  }
#ifdef _WIN32
  SetConsoleCtrlHandler(OnConsoleEvent, TRUE);
#else
  std::signal(SIGINT, OnSignal);
  std::signal(SIGTERM, OnSignal);
#endif
  while (!g_stop) {
    server.Poll(250);
  }
  ITC_LOG_INFO("stopped");
  return 0;
}
