// The program's start ("A4 brought forward" in docs/archived_docs/rexglue-removal.md):
// our own `main`, which sets up the flags, the paths, the log and SDL, maps
// guest memory (src/memory/mapping.h), writes the image's data into it
// (compiled in since E5's step 8: src/image/image.h), starts our audio output and the game's main
// thread (one of ours, in our start-up, src/app/start_up.cpp, in place of
// the game's xstart), and runs the main thread's event loop. Since E2 (step
// 5) the SDK's Runtime (its memory, kernel, loader and VFS) isn't made, and
// since A4 (E4's step 4) the flags, the paths and the log file are ours too.
// Before 2026-11-15 the SDK's main() and its ReXApp
// did all this (rexglue-sdk/src/ui/windowed_app_main_sdl.cpp and
// rex_app.cpp, no longer built into our executable); what they did that we
// don't need (their window, ImGui overlays, achievement toasts, the GPU
// plugin) is left out.

#include "archive/asset_cache.h"
#include "helpers/executable.h"
#include "app/launcher_start.h"
#include "app/progress_window.h"
#include "lifted/lifted.h"
#include <fstream>
#include "app/app.h"
#include "threads/threads.h"
#include "memory/kernel_variables.h"
#include "image/image.h"
#include "memory/mapping.h"
#if defined(ITC_MODDING_ENABLED)
#include "mods/loader.h"
#endif

#include "audio/native_audio.h"
#include "base/crash_log.h"
#include "base/flags.h"
#include "base/log.h"
#include "debug/profile_samples.h"
#include "debug/thread_cpu.h"
#include "game_data/game_data.h"
#include "guest_code.h"
#include "input/gamepads.h"
#include "input/keyboard.h"
#include "multiplayer/client.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <itc_version.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// The start-up's flags (the SDK's until A4, same names and defaults; its
// user_data_root, update_data_root, cache_root and metadata_root, which
// nothing used, are gone: given, they're reported as unknown).
ITC_FLAG_STRING(game_data_root, "", "Runtime",
                "The game's files (DATA/); empty: the executable's folder. "
                "itc.toml may set it too");
ITC_FLAG_STRING(log_level, "info", "Log",
                "Log level: trace, debug, info, warn, error, critical, off (off: no log file)");
ITC_FLAG_STRING(log_file, "", "Log", "Log file path (empty: logs/itc_<n>.log, the next number)");
ITC_FLAG_BOOL(log_verbose, false, "Log", "Log at trace (debug) when log_level is info");
ITC_FLAG_STRING(video_driver, "", "UI/Window",
                "SDL video driver to use, such as \"wayland\" or \"x11\". Empty picks SDL's "
                "default for the session");

namespace app {
namespace {

constexpr const char* kName = "itc";

// The message box when the game's files are missing or can't be read; the log
// says which and why.
constexpr const char* kFilesNotFound = "Game files not found";

struct Paths {
  std::filesystem::path game_data;
  std::filesystem::path config;
};

std::atomic<bool> g_quitting{false};

std::mutex g_queue_mutex;
std::deque<std::function<void()>> g_queue;
uint32_t g_wake_event = 0;

// The executable's folder (itc.toml, logs/ and, by default, the game's
// files are there).
std::filesystem::path ExecutableFolder() {
  std::error_code error;
  const std::filesystem::path folder = helpers::ExecutableFolder(error);
  return error ? std::filesystem::current_path() : folder;
}

// The game's files: --game_data_root (the command line or itc.toml), else
// the executable's folder.
Paths ResolvePaths(const std::filesystem::path& exe_dir) {
  Paths paths;
  paths.config = exe_dir / (std::string(kName) + ".toml");
  const std::string& root = ITC_FLAG(game_data_root);
  paths.game_data = root.empty() ? exe_dir : std::filesystem::path(root);
  return paths;
}

// The log: our file (logs/itc_<n>.log next to the executable, or --log_file;
// none with log_level off; the shader translator's lines come into it
// through its shims, src/translator_shims/).
void SetUpLogging(const std::filesystem::path& exe_dir, const Paths& paths,
                  const std::vector<std::string>& others) {
  std::string level = ITC_FLAG(log_level);
  if (ITC_FLAG(log_verbose) && level == "info") {
    level = "trace";
  }
  if (level == "off") {
    base::StartLogFile("", level);
  } else {
    const std::string& file = ITC_FLAG(log_file);
    base::StartLogFile(file.empty() ? base::NextLogPath(exe_dir / "logs", kName).string() : file,
                       level);
  }
  base::InstallCrashLog(exe_dir);
  ITC_LOG_INFO("{} starting", kName);
  ITC_LOG_INFO("  Game directory: {}", paths.game_data.string());
  base::flags::WarnAboutProblems();
  for (const std::string& other : others) {
    ITC_LOG_WARN("flags: not a flag on the command line: {}", other);
  }
  base::LogFlags();
}

bool SetUpSdl() {
  if (const std::string& driver = ITC_FLAG(video_driver); !driver.empty()) {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, driver.c_str());
  }
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
    ITC_LOG_ERROR("SDL_InitSubSystem(SDL_INIT_VIDEO) failed: {}", SDL_GetError());
    return false;
  }
  g_wake_event = SDL_RegisterEvents(1);
  if (g_wake_event == 0) {
    ITC_LOG_ERROR("SDL_RegisterEvents failed: {}", SDL_GetError());
    return false;
  }
  return true;
}

// With logging off (the shipped itc.toml), a start-up error still goes to
// logs/error.log, so a player has something to send.
void WriteErrorFile(const std::string& message) {
  const std::filesystem::path folder = ExecutableFolder() / "logs";
  std::error_code error;
  std::filesystem::create_directories(folder, error);
  std::ofstream out(folder / "error.log", std::ios::app);
  const std::time_t now = std::time(nullptr);
  char stamp[32] = {};
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &local);
  out << "[" << stamp << "] [error] [itc] " << message << "\n";
}

void LogFailure(const std::string& line) {
  if (base::LogEnabled(base::LogLevel::kError)) {
    ITC_LOG_ERROR("{}", line);
  } else {
    WriteErrorFile(line);
  }
}

// Main thread. Over the game's window, once there is one.
void ShowFailure(const std::string& message) {
  SDL_Window* parent = nullptr;
  if (SDL_Window** windows = SDL_GetWindows(nullptr)) {
    parent = windows[0];
    SDL_free(windows);
  }
  // The main window's title (src/native/app_window.cpp).
  if (!SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "itc " ITC_VERSION, message.c_str(),
                                parent)) {
    std::fprintf(stderr, "%s\n", message.c_str());
  }
}

// An error the game can't start after: shown in a message box, and logged
// with `details`.
void Fail(const std::string& message, const std::string& details = "") {
  LogFailure(message + details);
  ShowFailure(message);
}

// A path as UTF-8, for the log.
std::string Utf8(const std::filesystem::path& path) {
  const std::u8string text = path.u8string();
  return std::string(text.begin(), text.end());
}

// The game's files: the root our file layer reads from (src/game_data/).
// Files every start needs are looked for (the first one the game opens and
// the main archives): without them the game aborts with no message, in the
// Xbox's dirty disc screen.
bool CheckGameData(const Paths& paths) {
  constexpr const char* kMessage = kFilesNotFound;
  std::error_code error;
  if (!std::filesystem::is_directory(paths.game_data, error)) {
    Fail(kMessage, ". No such folder: " + Utf8(paths.game_data));
    return false;
  }
  game_data::SetRoot(paths.game_data);
  std::string missing;
  for (const char* file :
       {"DATA\\DEBUG\\DEBFONT.XPR", "DATA\\BUILD\\TXR\\BUILD.TOC",
        "DATA\\BUILD\\TXR\\BUILD.DAT", "DATA\\BUILD\\TXR\\BUILD_CRS.TOC",
        "DATA\\BUILD\\TXR\\BUILD_CRS.DAT"}) {
    if (!game_data::Find(file)) {
      missing += std::string(missing.empty() ? "" : ", ") + file;
    }
  }
  if (!missing.empty()) {
    Fail(kMessage, ". Missing in " + Utf8(paths.game_data) + ": " + missing);
    return false;
  }
  return true;
}

// --asset_cache's first launch: the cache made behind a small window with its
// progress, before the game starts. Skipped or failed, the game starts
// without it, and the next launch goes on with it.
void MakeAssetCache(const std::filesystem::path& exe_dir) {
  struct Build {
    archive::AssetCacheProgress progress;
    std::atomic<bool> finished{false};
  } build;
  std::thread thread([&] {
    archive::AssetCache_Build(build.progress);
    build.finished = true;
  });
  const ProgressWindow window = {
      "Import Tuner Challenge", "Building asset cache...",
      [](void* user) {
        const Build& b = *static_cast<const Build*>(user);
        const uint64_t total = b.progress.total;
        return b.finished ? -1 : total ? int(b.progress.done * 1000 / total) : 0;
      },
      &build};
  const int shown = ShowProgressWindow(window, exe_dir);
  if (shown != 1) {
    build.progress.stop = true;
  }
  thread.join();
  if (!build.progress.error.empty()) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, kName,
                             ("The asset cache wasn't built. " + build.progress.error +
                              "\n\nThe game starts without it.")
                                 .c_str(),
                             nullptr);
  } else if (shown < 0) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, kName,
                             "The asset cache wasn't built: its progress window needs Qt 6 and "
                             "itcprogress.so next to itc. It can be built without the window with "
                             "--build_asset_cache=true.\n\nThe game starts without it.",
                             nullptr);
  }
}

void Wake() {
  SDL_Event event{};
  event.type = g_wake_event;
  SDL_PushEvent(&event);
}

void RunQueued() {
  std::deque<std::function<void()>> functions;
  {
    std::lock_guard lock(g_queue_mutex);
    functions.swap(g_queue);
  }
  for (auto& function : functions) {
    function();
  }
}

// Closing: as ReXApp::OnClosing did, less the SDK's title termination (the
// game's threads are ours and end with the process): the log flushed, the
// process exited at once.
[[noreturn]] void Close() {
  ITC_LOG_INFO("Window closing, shutting down...");
  multiplayer::Shutdown();  // the opponent told, not left to time out
  ITC_LOG_INFO("Hard-exiting process.");
  std::_Exit(0);
}

// The main thread's loop: SDL's events (SDL_RunOnMainThread's callbacks run
// in SDL_WaitEvent), our queue, and a close.
void RunLoop() {
  while (!g_quitting.load()) {
    SDL_Event event;
    if (!SDL_WaitEvent(&event)) {
      ITC_LOG_ERROR("SDL_WaitEvent failed: {}", SDL_GetError());
      break;
    }
    if (event.type == g_wake_event) {
      RunQueued();
    } else if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
      Close();
    }
  }
  Close();
}

}  // namespace

void RunOnMainThread(std::function<void()> function) {
  {
    std::lock_guard lock(g_queue_mutex);
    g_queue.push_back(std::move(function));
  }
  Wake();
}

void RequestQuit() {
  g_quitting = true;
  Wake();
}

void StopForReadError(const std::string& details) {
  static constexpr const char* kMessage = kFilesNotFound;
  static std::atomic<bool> stopping{false};
  const auto show_and_exit = [] {
    ShowFailure(kMessage);
    std::_Exit(EXIT_FAILURE);
  };
  // Only the first is shown; a later one (another thread's) is logged.
  LogFailure(std::string(kMessage) + ". " + details);
  if (!stopping.exchange(true)) {
    if (SDL_IsMainThread()) {
      show_and_exit();
    }
    RunOnMainThread(show_and_exit);
  }
  // The caller has no data to go on with: it waits for the exit.
  for (;;) {
    std::this_thread::sleep_for(std::chrono::hours(1));
  }
}

}  // namespace app

ITC_FLAG_BOOL(first_time_launch, false, "UI",
              "Start itcconfig (the settings window, next to the executable) instead of "
              "the game; it sets this back to false in itc.toml when it saves "
              "(docs/archived_docs/launcher.md)");

ITC_FLAG_DECLARE(bool, delta_time);
ITC_FLAG_DECLARE(int32_t, max_fps);
ITC_FLAG_DECLARE(std::string, renderer);
#if defined(ITC_ENHANCED_RENDERING)
ITC_FLAG_DECLARE(bool, vr_headset);
#endif

ITC_FLAG_STRING(check_call_targets, "", "ITC",
                "A file of addresses (hex, a line each; itc_recomp/tools/call_targets.py "
                "writes it): log those with no entry in the dispatch table, and exit");

ITC_FLAG_BOOL(build_asset_cache, false, "ITC",
              "Make the asset cache (docs/asset-cache.md) from the game's archives, or go on "
              "with one that was stopped, and exit");

int main(int argc, char* argv[]) {
  // The flags: the command line, then itc.toml for what it didn't set (so
  // itc.toml may set game_data_root too).
  const std::vector<std::string> others = base::flags::ParseCommandLine(argc, argv);
  const std::filesystem::path exe_dir = app::ExecutableFolder();
  base::flags::LoadConfig(exe_dir / "itc.toml");
  if (ITC_FLAG(first_time_launch) && app::StartLauncher(exe_dir, argc, argv)) {
    return 0;  // Windows: itcconfig runs beside us, and starts the game itself
  }
#if defined(ITC_ENHANCED_RENDERING)
  // A headset needs every frame of its own to move (docs/vulkan-vr.md).
  if (ITC_FLAG(renderer) == "vulkan-vr" && ITC_FLAG(vr_headset)) {
    ITC_FLAG(delta_time) = true;
  }
#endif
  // Without --delta_time the frames between ticks only redraw the tick's
  // state, so the frame rate is 30, whatever --max_fps says
  // (docs/less-threads.md, item 1).
  if (!ITC_FLAG(delta_time)) {
    ITC_FLAG(max_fps) = 30;
  }
  const app::Paths paths = app::ResolvePaths(exe_dir);
  app::SetUpLogging(exe_dir, paths, others);
  // --check_call_targets: every address our code calls by a constant, as
  // itc_recomp/tools/call_targets.py lists them, looked up in the dispatch
  // table; the ones with no entry are logged, and the program ends.
  if (const std::string& list = ITC_FLAG(check_call_targets); !list.empty()) {
    std::ifstream in(list);
    std::string line;
    int missing = 0, checked = 0;
    while (std::getline(in, line)) {
      if (line.empty() || line[0] == '#') {
        continue;
      }
      uint32_t address = uint32_t(std::strtoul(line.c_str(), nullptr, 16));
      checked++;
      if (!lifted::Find(address)) {
        missing++;
        ITC_LOG_ERROR("check_call_targets: {} has no entry in the dispatch table", line);
      }
    }
    ITC_LOG_INFO("check_call_targets: {} of {} addresses have no entry", missing, checked);
    return missing ? EXIT_FAILURE : EXIT_SUCCESS;
  }
  if (!app::CheckGameData(paths) || !app::SetUpSdl()) {
    return EXIT_FAILURE;
  }
  // Before guest memory is mapped: making the cache takes a few hundred MB,
  // which the 32-bit build has no room for after it.
  if (ITC_FLAG(build_asset_cache)) {
    archive::AssetCacheProgress progress;
    return archive::AssetCache_Build(progress) ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  if (archive::AssetCache_Missing()) {
    app::MakeAssetCache(exe_dir);
  }
  // Guest memory (ours: src/memory/mapping.h), before anything that
  // allocates in it.
  if (!memory::MapGuest()) {
    app::Fail("Failed to map guest memory");
    return EXIT_FAILURE;
  }
  debug::ThreadCpu_Start();
  debug::NameCurrentThread("host main (window, input)");
  debug::ProfileSamples_Start();
  input::Gamepads_Start([](std::function<void()> function) {
    app::RunOnMainThread(std::move(function));
  });
  input::Keyboard_Start();
  // The image's data in guest memory (compiled in: src/image/image.h), the
  // kernel variables bound.
  image::CopyInto();
  memory::BindKernelVariables();
  native_audio::Start();
  // Before the game runs anything: mods change its functions only here.
#if defined(ITC_MODDING_ENABLED)
  mods::Load(exe_dir);
#endif
  // The game's main thread: one of our threads (E1, src/threads/) running
  // our start-up (src/app/start_up.cpp) with the image's stack size.
  if (!threads::Enabled()) {
    app::Fail("--native_threads=false is no longer supported");
    return EXIT_FAILURE;
  }
  std::thread main_thread = threads::StartMainThread(image::kStackSize, app::StartUp);
  std::thread waiter([thread = std::move(main_thread)]() mutable {
    thread.join();
    ITC_LOG_INFO("Execution complete");
    app::RequestQuit();
  });
  waiter.detach();
  app::RunLoop();
  debug::ProfileSamples_Stop();
  return EXIT_SUCCESS;
}
