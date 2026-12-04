#include "profile_samples.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>

#include "base/flags.h"
#include "base/log.h"

ITC_FLAG_STRING(profile_samples, "", "ITC",
                "Windows only: sample each busy thread's instruction pointer about 1,000 times "
                "a second into this file, for itc_recomp/tools/samples_report.py");
ITC_FLAG_INT32(profile_samples_rate, 1000, "ITC",
               "--profile_samples' samples a second per thread (the system timer's 1 ms "
               "limits it to about 1,000)");

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <timeapi.h>
#include <tlhelp32.h>
#pragma comment(lib, "winmm")  // timeBeginPeriod
#else
#include <unistd.h>
#endif

// Our threads' names, by ID: a fixed table written once a slot (the slot's
// name first, its ID last), read by the sampler.
namespace {

struct NamedThread {
  std::atomic<uint32_t> id{0};
  char name[60] = {};
};
constexpr int kNamedThreads = 128;
NamedThread g_named[kNamedThreads];
std::atomic<int> g_named_count{0};

uint32_t CurrentThreadId() {
#ifdef _WIN32
  return GetCurrentThreadId();
#else
  return uint32_t(gettid());
#endif
}

// The name given to thread `id`, or null.
const char* NameOf(uint32_t id) {
  const int count = std::min(g_named_count.load(std::memory_order_acquire), kNamedThreads);
  const char* found = nullptr;
  for (int i = 0; i < count; i++) {
    if (g_named[i].id.load(std::memory_order_acquire) == id) {
      found = g_named[i].name;  // the last one given wins (IDs are reused)
    }
  }
  return found;
}

}  // namespace

namespace debug {

void NameCurrentThread(std::string_view name) {
  const int slot = g_named_count.fetch_add(1, std::memory_order_acq_rel);
  if (slot >= kNamedThreads) {
    return;
  }
  NamedThread& t = g_named[slot];
  const size_t n = std::min(name.size(), sizeof(t.name) - 1);
  std::memcpy(t.name, name.data(), n);
  t.name[n] = 0;
  t.id.store(CurrentThreadId(), std::memory_order_release);
}

}  // namespace debug

#ifdef _WIN32

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <ctime>
#include <format>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

// The file (text, appended to every 2 s and at exit; version 1):
//   start <local time as the log writes it>   the run's second 0
//   rate <samples a second asked for>
//   exe <base>                                our executable's load address
//   module <base> <size> <name>               each loaded module, once
//   export <base> <rva> <name>                its exported functions
//   thread <id> [<name>]                      a sampled thread, named when known
//   second <s> ticks <n>                      sampling rounds in second s
//   cpu <s> <id> <us>                         a thread's CPU time in second s
//   s <s> <id> <address> <count>              samples at an address
// Addresses and sizes in hex. Waits show as samples on the return of
// ntdll's wait calls, named by its exports.
namespace {

constexpr auto kRefresh = std::chrono::milliseconds(250);
constexpr auto kFlush = std::chrono::seconds(2);
// A thread is sampled while its CPU time grew by this much in the last
// refresh (250 ms): idle threads aren't suspended at all.
constexpr uint64_t kBusyUnits = 10'000;  // 1 ms in 100 ns units

uint64_t Units(const FILETIME& t) {
  return (uint64_t(t.dwHighDateTime) << 32) | t.dwLowDateTime;
}

std::string Utf8(const wchar_t* text) {
  char out[512] = {};
  WideCharToMultiByte(CP_UTF8, 0, text, -1, out, sizeof(out) - 1, nullptr, nullptr);
  return out;
}

// Windows 10's thread descriptions, where there are any.
std::string DescriptionOf(HANDLE thread) {
  using GetDescription = HRESULT(WINAPI*)(HANDLE, PWSTR*);
  static const auto get = reinterpret_cast<GetDescription>(reinterpret_cast<void*>(
      GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetThreadDescription")));
  std::string name;
  PWSTR description = nullptr;
  if (get && thread && SUCCEEDED(get(thread, &description)) && description) {
    name = Utf8(description);
    LocalFree(description);
  }
  return name;
}

// A module's exported functions as "export" lines (forwarders left out),
// the module held loaded while it's read.
void WriteExports(std::string& out, uintptr_t base) {
  HMODULE held = nullptr;
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                          reinterpret_cast<LPCWSTR>(base), &held)) {
    return;
  }
  const auto* image = reinterpret_cast<const uint8_t*>(base);
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
  if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
    if (nt->Signature == IMAGE_NT_SIGNATURE &&
        nt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
        nt->OptionalHeader.NumberOfRvaAndSizes > IMAGE_DIRECTORY_ENTRY_EXPORT) {
      const IMAGE_DATA_DIRECTORY dir =
          nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
      if (dir.VirtualAddress && dir.Size) {
        const auto* exports =
            reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(image + dir.VirtualAddress);
        const auto* names = reinterpret_cast<const uint32_t*>(image + exports->AddressOfNames);
        const auto* ordinals =
            reinterpret_cast<const uint16_t*>(image + exports->AddressOfNameOrdinals);
        const auto* functions =
            reinterpret_cast<const uint32_t*>(image + exports->AddressOfFunctions);
        for (DWORD i = 0; i < exports->NumberOfNames; i++) {
          if (ordinals[i] >= exports->NumberOfFunctions) {
            continue;
          }
          const uint32_t rva = functions[ordinals[i]];
          if (rva == 0 || (rva >= dir.VirtualAddress && rva < dir.VirtualAddress + dir.Size)) {
            continue;  // a forwarder's text, not code
          }
          out += std::format("export {:x} {:x} {}\n", base, rva,
                             reinterpret_cast<const char*>(image + names[i]));
        }
      }
    }
  }
  FreeLibrary(held);
}

struct Key {
  uint64_t address;
  uint32_t thread;
  bool operator==(const Key&) const = default;
};
struct KeyHash {
  size_t operator()(const Key& k) const {
    return size_t((k.address * 0x9E3779B97F4A7C15ull) ^ (uint64_t(k.thread) << 7));
  }
};

struct Second {
  uint32_t ticks = 0;
  std::unordered_map<Key, uint32_t, KeyHash> counts;
  std::map<uint32_t, uint64_t> cpu;  // 100 ns units by thread
};

struct Watched {
  HANDLE handle = nullptr;
  uint64_t cpu = 0;  // the last refresh's user + kernel time
  bool busy = false;
  bool seen = false;  // still in the last snapshot
};

class Sampler {
 public:
  explicit Sampler(std::string path) : path_(std::move(path)) {}

  bool Start() {
    std::FILE* f = std::fopen(path_.c_str(), "wb");
    if (!f) {
      ITC_LOG_ERROR("profile samples: couldn't write {}", path_);
      return false;
    }
    std::fclose(f);
    thread_ = std::thread([this] { Run(); });
    return true;
  }

  void Stop() {
    {
      std::lock_guard lock(mutex_);
      stop_ = true;
    }
    if (thread_.joinable()) {
      thread_.join();
    }
  }

 private:
  void Run() {
    debug::NameCurrentThread("profile sampler");
    self_ = GetCurrentThreadId();
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    timeBeginPeriod(1);
    const int rate = std::clamp(ITC_FLAG(profile_samples_rate), 1, 1000);
    LARGE_INTEGER frequency, start;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&start);
    {
      // The start in the log's form, so a second can be found among its lines.
      const auto now = std::chrono::system_clock::now();
      const std::time_t seconds = std::chrono::system_clock::to_time_t(now);
      const auto ms =
          std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
      std::tm local{};
      localtime_s(&local, &seconds);
      pending_ += std::format(
          "# itc profile samples, version 1 (itc_recomp/tools/samples_report.py)\n"
          "start {:04}-{:02}-{:02} {:02}:{:02}:{:02}.{:03}\nrate {}\nexe {:x}\n",
          local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min,
          local.tm_sec, ms.count(), rate, reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)));
    }
    ITC_LOG_INFO("profile samples: {} a second per busy thread into {}", rate, path_);
    const int64_t interval = frequency.QuadPart / rate;
    int64_t next = start.QuadPart;
    auto last_refresh = std::chrono::steady_clock::time_point{};
    auto last_flush = std::chrono::steady_clock::now();
    uint32_t refresh_second = 0;
    while (true) {
      {
        std::lock_guard lock(mutex_);
        if (stop_) {
          break;
        }
      }
      LARGE_INTEGER now;
      QueryPerformanceCounter(&now);
      const uint32_t second = uint32_t((now.QuadPart - start.QuadPart) / frequency.QuadPart);
      const auto clock = std::chrono::steady_clock::now();
      if (clock - last_refresh >= kRefresh) {
        Refresh(refresh_second);
        refresh_second = second;
        last_refresh = clock;
      }
      SampleOnce(seconds_[second]);
      if (clock - last_flush >= kFlush) {
        Flush(second);
        last_flush = clock;
      }
      // The next round on the rate's grid; a late one starts the grid over.
      next += interval;
      QueryPerformanceCounter(&now);
      if (next < now.QuadPart) {
        next = now.QuadPart;
      } else {
        const int64_t wait_ms = (next - now.QuadPart) * 1000 / frequency.QuadPart;
        Sleep(DWORD(std::max<int64_t>(wait_ms, 1)));
      }
    }
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    Refresh(uint32_t((now.QuadPart - start.QuadPart) / frequency.QuadPart));
    Flush(UINT32_MAX);
    for (auto& [id, w] : watched_) {
      CloseHandle(w.handle);
    }
    timeEndPeriod(1);
  }

  // The process's threads again: new ones opened, ended ones closed, each
  // one's CPU time since the last refresh counted to `second` and whether
  // it's busy enough to sample.
  void Refresh(uint32_t second) {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
      return;
    }
    const DWORD process = GetCurrentProcessId();
    for (auto& [id, w] : watched_) {
      w.seen = false;
    }
    THREADENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    for (BOOL more = Thread32First(snapshot, &entry); more;
         more = Thread32Next(snapshot, &entry)) {
      if (entry.th32OwnerProcessID != process || entry.th32ThreadID == self_) {
        continue;
      }
      auto [it, made] = watched_.try_emplace(entry.th32ThreadID);
      Watched& w = it->second;
      if (made) {
        w.handle = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT |
                                  THREAD_QUERY_INFORMATION,
                              FALSE, entry.th32ThreadID);
        if (!w.handle) {
          watched_.erase(it);
          continue;
        }
      }
      w.seen = true;
      FILETIME created, exited, kernel, user;
      if (GetThreadTimes(w.handle, &created, &exited, &kernel, &user)) {
        const uint64_t cpu = Units(kernel) + Units(user);
        const uint64_t grew = made ? 0 : cpu - w.cpu;
        w.busy = made || grew >= kBusyUnits;
        if (grew) {
          seconds_[second].cpu[entry.th32ThreadID] += grew;
        }
        w.cpu = cpu;
      }
    }
    CloseHandle(snapshot);
    for (auto it = watched_.begin(); it != watched_.end();) {
      if (!it->second.seen) {
        CloseHandle(it->second.handle);
        it = watched_.erase(it);
      } else {
        ++it;
      }
    }
  }

  // One round: each busy thread stopped, its instruction pointer read, and
  // let go. Between SuspendThread and ResumeThread nothing here allocates,
  // logs or locks: the stopped thread may hold the heap's or the loader's
  // lock. The count is kept after it's running again.
  void SampleOnce(Second& second) {
    second.ticks++;
    for (auto& [id, w] : watched_) {
      if (!w.busy) {
        continue;
      }
      if (SuspendThread(w.handle) == DWORD(-1)) {
        continue;
      }
      // SuspendThread returns before the thread has stopped; GetThreadContext
      // waits for it.
      alignas(16) CONTEXT context;
      std::memset(&context, 0, sizeof(context));
      context.ContextFlags = CONTEXT_CONTROL;
      const BOOL read = GetThreadContext(w.handle, &context);
      ResumeThread(w.handle);
      if (read) {
        second.counts[Key{context.Rip, id}]++;
      }
    }
  }

  // Writes the seconds before `before` (all of them with UINT32_MAX), with
  // any modules and thread names not written yet, appended to the file.
  void Flush(uint32_t before) {
    WriteModules();
    std::set<uint32_t> threads;
    for (auto it = seconds_.begin(); it != seconds_.end() && it->first < before;) {
      const uint32_t s = it->first;
      const Second& second = it->second;
      pending_ += std::format("second {} ticks {}\n", s, second.ticks);
      for (const auto& [id, units] : second.cpu) {
        pending_ += std::format("cpu {} {} {}\n", s, id, units / 10);
      }
      for (const auto& [key, count] : second.counts) {
        pending_ += std::format("s {} {} {:x} {}\n", s, key.thread, key.address, count);
        threads.insert(key.thread);
      }
      it = seconds_.erase(it);
    }
    for (const uint32_t id : threads) {
      if (named_.count(id)) {
        continue;
      }
      std::string name;
      if (const char* ours = NameOf(id)) {
        name = ours;
      } else if (const auto w = watched_.find(id); w != watched_.end()) {
        name = DescriptionOf(w->second.handle);
      }
      if (!name.empty()) {
        named_.insert(id);
        pending_ += std::format("thread {} {}\n", id, name);
      } else if (unnamed_.insert(id).second) {
        pending_ += std::format("thread {}\n", id);
      }
    }
    if (std::FILE* f = std::fopen(path_.c_str(), "ab")) {
      std::fwrite(pending_.data(), 1, pending_.size(), f);
      std::fclose(f);
      pending_.clear();
    }
  }

  void WriteModules() {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
      return;
    }
    MODULEENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    for (BOOL more = Module32FirstW(snapshot, &entry); more;
         more = Module32NextW(snapshot, &entry)) {
      const uintptr_t base = reinterpret_cast<uintptr_t>(entry.modBaseAddr);
      if (!modules_.insert(base).second) {
        continue;
      }
      pending_ += std::format("module {:x} {:x} {}\n", base, entry.modBaseSize,
                              Utf8(entry.szModule));
      WriteExports(pending_, base);
    }
    CloseHandle(snapshot);
  }

  std::string path_;
  std::thread thread_;
  std::mutex mutex_;
  bool stop_ = false;
  DWORD self_ = 0;
  std::map<DWORD, Watched> watched_;
  std::map<uint32_t, Second> seconds_;
  std::set<uintptr_t> modules_;
  std::set<uint32_t> named_, unnamed_;
  std::string pending_;
};

Sampler* g_sampler = nullptr;

}  // namespace

namespace debug {

void ProfileSamples_Start() {
  const std::string& path = ITC_FLAG(profile_samples);
  if (path.empty() || g_sampler) {
    return;
  }
  g_sampler = new Sampler(path);
  if (!g_sampler->Start()) {
    delete g_sampler;
    g_sampler = nullptr;
  }
}

void ProfileSamples_Stop() {
  if (g_sampler) {
    g_sampler->Stop();
    delete g_sampler;
    g_sampler = nullptr;
  }
}

}  // namespace debug

#else

namespace debug {

void ProfileSamples_Start() {
  if (!ITC_FLAG(profile_samples).empty()) {
    ITC_LOG_INFO("profile samples: Windows only (on Linux, profile with perf)");
  }
}

void ProfileSamples_Stop() {}

}  // namespace debug

#endif
