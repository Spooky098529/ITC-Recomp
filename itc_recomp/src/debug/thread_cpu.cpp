#include <format>
#include "thread_cpu.h"

#include "base/flags.h"
#include "base/log.h"

ITC_FLAG_BOOL(log_thread_cpu, false, "ITC",
              "Log each busy thread's CPU use by name every 2 s");

#ifdef _WIN32

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <tlhelp32.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// Windows (2026-11-29, for an Athlon II on Windows 7): each thread's CPU time
// from GetThreadTimes, the threads by a snapshot of the process's; named by
// their description where Windows has one (10 on), else by ID, the [t<ID>] of
// the log's lines. No context switches or faults, as Linux's has.
namespace {

constexpr auto kInterval = std::chrono::seconds(2);
constexpr double kListedShare = 0.05;

struct ThreadSample {
  std::string name;
  uint64_t user = 0, system = 0;  // 100 ns units
};

uint64_t Units(const FILETIME& t) {
  return (uint64_t(t.dwHighDateTime) << 32) | t.dwLowDateTime;
}

std::string NameOf(HANDLE thread) {
  using GetDescription = HRESULT(WINAPI*)(HANDLE, PWSTR*);
  static const auto get = reinterpret_cast<GetDescription>(reinterpret_cast<void*>(
      GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetThreadDescription")));
  std::string name;
  PWSTR description = nullptr;
  if (get && SUCCEEDED(get(thread, &description)) && description) {
    char utf8[128] = {};
    WideCharToMultiByte(CP_UTF8, 0, description, -1, utf8, sizeof(utf8) - 1, nullptr, nullptr);
    name = utf8;
    LocalFree(description);
  }
  return name;
}

// Where a thread started, as "module+offset" (e.g. a driver's DLL), for
// threads with no description (all of them on Windows 7): looked up once
// per thread through ntdll's NtQueryInformationThread (class 9, the
// Win32 start address).
std::string StartOf(DWORD tid) {
  using QueryThread = LONG(WINAPI*)(HANDLE, ULONG, PVOID, ULONG, PULONG);
  static const auto query = reinterpret_cast<QueryThread>(reinterpret_cast<void*>(
      GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread")));
  if (!query) {
    return {};
  }
  HANDLE thread = OpenThread(THREAD_QUERY_INFORMATION, FALSE, tid);
  if (!thread) {
    return {};
  }
  void* start = nullptr;
  const LONG status = query(thread, 9, &start, sizeof(start), nullptr);
  CloseHandle(thread);
  if (status < 0 || !start) {
    return {};
  }
  HMODULE module = nullptr;
  wchar_t path[MAX_PATH] = {};
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                              GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          static_cast<LPCWSTR>(start), &module) ||
      !GetModuleFileNameW(module, path, MAX_PATH)) {
    return std::format("start {:X}", reinterpret_cast<uintptr_t>(start));
  }
  const wchar_t* base = path;
  for (const wchar_t* c = path; *c; c++) {
    if (*c == L'\\' || *c == L'/') {
      base = c + 1;
    }
  }
  char utf8[MAX_PATH] = {};
  WideCharToMultiByte(CP_UTF8, 0, base, -1, utf8, sizeof(utf8) - 1, nullptr, nullptr);
  return std::format("{}+{:X}", utf8,
                     reinterpret_cast<uintptr_t>(start) - reinterpret_cast<uintptr_t>(module));
}

std::map<DWORD, ThreadSample> SampleThreads() {
  static std::map<DWORD, std::string> starts;  // the sampler's thread only
  std::map<DWORD, ThreadSample> samples;
  const DWORD process = GetCurrentProcessId();
  HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
  if (snapshot == INVALID_HANDLE_VALUE) {
    return samples;
  }
  THREADENTRY32 entry{};
  entry.dwSize = sizeof(entry);
  for (BOOL more = Thread32First(snapshot, &entry); more; more = Thread32Next(snapshot, &entry)) {
    if (entry.th32OwnerProcessID != process) {
      continue;
    }
    HANDLE thread = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ThreadID);
    if (!thread) {
      continue;
    }
    FILETIME created, exited, kernel, user;
    if (GetThreadTimes(thread, &created, &exited, &kernel, &user)) {
      ThreadSample& s = samples[entry.th32ThreadID];
      s.user = Units(user);
      s.system = Units(kernel);
      s.name = NameOf(thread);
      if (s.name.empty()) {
        auto [it, added] = starts.try_emplace(entry.th32ThreadID);
        if (added) {
          it->second = StartOf(entry.th32ThreadID);
        }
        s.name = it->second;
      }
    }
    CloseHandle(thread);
  }
  CloseHandle(snapshot);
  return samples;
}

bool SampleMachine(uint64_t& busy, uint64_t& total) {
  FILETIME idle, kernel, user;
  if (!GetSystemTimes(&idle, &kernel, &user)) {
    return false;
  }
  total = Units(kernel) + Units(user);  // kernel time includes idle time
  busy = total - Units(idle);
  return true;
}

class Sampler {
 public:
  void Start() { thread_ = std::thread([this] { Run(); }); }
  void Stop() {
    {
      std::lock_guard lock(mutex_);
      stop_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) {
      thread_.join();
    }
  }

 private:
  void Run() {
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    ITC_LOG_INFO("thread cpu: sampling every {} s, {} CPUs", kInterval.count(),
                 info.dwNumberOfProcessors);
    auto previous = SampleThreads();
    uint64_t machine_busy = 0, machine_total = 0;
    const bool have_machine = SampleMachine(machine_busy, machine_total);
    auto last = std::chrono::steady_clock::now();
    while (true) {
      {
        std::unique_lock lock(mutex_);
        if (wake_.wait_for(lock, kInterval, [this] { return stop_; })) {
          return;
        }
      }
      const auto now = std::chrono::steady_clock::now();
      const double seconds = std::chrono::duration<double>(now - last).count();
      last = now;
      auto current = SampleThreads();
      struct Row {
        DWORD tid;
        const ThreadSample* s;
        double user, system;  // share of a core
      };
      std::vector<Row> rows;
      double process = 0;
      for (const auto& [tid, s] : current) {
        const auto it = previous.find(tid);
        const ThreadSample* p = it != previous.end() ? &it->second : nullptr;
        const Row r{tid, &s, (s.user - (p ? p->user : 0)) / 1e7 / seconds,
                    (s.system - (p ? p->system : 0)) / 1e7 / seconds};
        process += r.user + r.system;
        if (r.user + r.system >= kListedShare) {
          rows.push_back(r);
        }
      }
      std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
        return a.user + a.system > b.user + b.system;
      });
      std::string machine;
      uint64_t busy, total;
      if (have_machine && SampleMachine(busy, total) && total > machine_total) {
        machine = std::format(", machine {:.0f}% busy",
                              100.0 * (busy - machine_busy) / (total - machine_total));
        machine_busy = busy;
        machine_total = total;
      }
      std::string line;
      for (const Row& r : rows) {
        line += std::format(" | {}t{} {:.0f}% (sys {:.0f}%)",
                            r.s->name.empty() ? "" : r.s->name + " ", r.tid,
                            100 * (r.user + r.system), 100 * r.system);
      }
      ITC_LOG_INFO("thread cpu: process {:.0f}% of a core, {} threads{}{}", 100 * process,
                   current.size(), machine, line);
      previous = std::move(current);
    }
  }

  std::thread thread_;
  std::mutex mutex_;
  std::condition_variable wake_;
  bool stop_ = false;
};

Sampler* g_sampler = nullptr;

}  // namespace

namespace debug {

void ThreadCpu_Start() {
  if (ITC_FLAG(log_thread_cpu) && !g_sampler) {
    g_sampler = new Sampler();
    g_sampler->Start();
  }
}

void ThreadCpu_Stop() {
  if (g_sampler) {
    g_sampler->Stop();
  }
}

}  // namespace debug

#else

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <dirent.h>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>


namespace {

constexpr auto kInterval = std::chrono::seconds(2);
// Threads using less of a core than this aren't listed.
constexpr double kListedShare = 0.05;
// Threads spending more of a core than this in the kernel get their system
// calls sampled.
constexpr double kSyscallSampleShare = 0.10;

struct ThreadSample {
  std::string name;
  uint64_t user = 0, system = 0;  // clock ticks
  uint64_t voluntary = 0, involuntary = 0;  // context switches
  uint64_t minor_faults = 0, major_faults = 0;  // page faults (kernel time, not system calls)
  int cpu = -1;  // the CPU it last ran on
};

// /proc/<...>/stat: "tid (name) state ...". The name may hold spaces or
// parentheses, so fields are counted from the last ')'.
bool ReadStat(const std::string& path, ThreadSample& s) {
  std::ifstream f(path);
  std::string line;
  if (!std::getline(f, line)) {
    return false;
  }
  size_t open = line.find('('), close = line.rfind(')');
  if (open == std::string::npos || close == std::string::npos || close < open) {
    return false;
  }
  s.name = line.substr(open + 1, close - open - 1);
  // After ')': field 3 (state) onwards; minflt is 10, majflt 12, utime 14,
  // stime 15, processor 39.
  std::vector<std::string> fields;
  size_t pos = close + 2;
  while (pos < line.size()) {
    size_t end = line.find(' ', pos);
    if (end == std::string::npos) {
      end = line.size();
    }
    fields.push_back(line.substr(pos, end - pos));
    pos = end + 1;
  }
  if (fields.size() < 37) {
    return false;
  }
  s.minor_faults = std::stoull(fields[10 - 3]);
  s.major_faults = std::stoull(fields[12 - 3]);
  s.user = std::stoull(fields[14 - 3]);
  s.system = std::stoull(fields[15 - 3]);
  s.cpu = std::stoi(fields[39 - 3]);
  return true;
}

void ReadSwitches(const std::string& path, ThreadSample& s) {
  std::ifstream f(path);
  std::string line;
  while (std::getline(f, line)) {
    if (line.rfind("voluntary_ctxt_switches:", 0) == 0) {
      s.voluntary = std::stoull(line.substr(24));
    } else if (line.rfind("nonvoluntary_ctxt_switches:", 0) == 0) {
      s.involuntary = std::stoull(line.substr(27));
    }
  }
}

std::map<int, ThreadSample> SampleThreads() {
  std::map<int, ThreadSample> threads;
  DIR* dir = opendir("/proc/self/task");
  if (!dir) {
    return threads;
  }
  while (dirent* entry = readdir(dir)) {
    int tid = atoi(entry->d_name);
    if (tid <= 0) {
      continue;
    }
    std::string base = std::string("/proc/self/task/") + entry->d_name;
    ThreadSample s;
    if (ReadStat(base + "/stat", s)) {
      ReadSwitches(base + "/status", s);
      threads[tid] = s;
    }
  }
  closedir(dir);
  return threads;
}

// What a thread spending time in the kernel is doing: the system call it's
// in (first field of /proc/.../syscall: a number, "running" or -1), sampled
// `samples` times 4 ms apart.
std::string SampleSyscalls(int tid, int samples) {
  std::map<std::string, int> counts;
  std::string path = std::format("/proc/self/task/{}/syscall", tid);
  for (int i = 0; i < samples; i++) {
    std::ifstream f(path);
    std::string first;
    if (f >> first) {
      counts[first]++;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(4));
  }
  std::string out;
  for (const auto& [call, count] : counts) {
    out += std::format("{}{}x{}", out.empty() ? "" : " ", call, count);
  }
  return out;
}

// The whole machine's busy and total time (/proc/stat's "cpu" line), to see
// whether it's out of CPU as a whole.
bool SampleMachine(uint64_t& busy, uint64_t& total) {
  std::ifstream f("/proc/stat");
  std::string label;
  uint64_t v[8] = {};
  if (!(f >> label >> v[0] >> v[1] >> v[2] >> v[3] >> v[4] >> v[5] >> v[6] >> v[7]) ||
      label != "cpu") {
    return false;
  }
  total = 0;
  for (uint64_t x : v) {
    total += x;
  }
  busy = total - v[3] - v[4];  // less idle and iowait
  return true;
}

class ThreadCpu {
 public:
  void Start() {
    thread_ = std::thread([this] { Run(); });
  }

  void Stop() {
    {
      std::lock_guard lock(mutex_);
      stop_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) {
      thread_.join();
    }
  }

 private:
  void Run() {
    const double ticks_per_s = double(sysconf(_SC_CLK_TCK));
    const long cpus = sysconf(_SC_NPROCESSORS_ONLN);
    ITC_LOG_INFO("thread cpu: sampling every {} s, {} CPUs", kInterval.count(), cpus);
    auto previous = SampleThreads();
    uint64_t machine_busy = 0, machine_total = 0;
    bool have_machine = SampleMachine(machine_busy, machine_total);
    auto last = std::chrono::steady_clock::now();
    while (true) {
      {
        std::unique_lock lock(mutex_);
        if (wake_.wait_for(lock, kInterval, [this] { return stop_; })) {
          return;
        }
      }
      auto now = std::chrono::steady_clock::now();
      double seconds = std::chrono::duration<double>(now - last).count();
      last = now;
      auto current = SampleThreads();

      struct Row {
        int tid;
        const ThreadSample* s;
        double user, system;  // share of a core
        uint64_t voluntary, involuntary, minor_faults, major_faults;
      };
      std::vector<Row> rows;
      double process = 0;
      for (const auto& [tid, s] : current) {
        auto it = previous.find(tid);
        const ThreadSample* p = it != previous.end() ? &it->second : nullptr;
        Row r{tid, &s,
              (s.user - (p ? p->user : 0)) / ticks_per_s / seconds,
              (s.system - (p ? p->system : 0)) / ticks_per_s / seconds,
              s.voluntary - (p ? p->voluntary : 0), s.involuntary - (p ? p->involuntary : 0),
              s.minor_faults - (p ? p->minor_faults : 0), s.major_faults - (p ? p->major_faults : 0)};
        process += r.user + r.system;
        if (r.user + r.system >= kListedShare) {
          rows.push_back(r);
        }
      }
      std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
        return a.user + a.system > b.user + b.system;
      });

      std::string machine;
      uint64_t busy, total;
      if (have_machine && SampleMachine(busy, total) && total > machine_total) {
        machine = std::format(", machine {:.0f}% busy",
                              100.0 * (busy - machine_busy) / (total - machine_total));
        machine_busy = busy;
        machine_total = total;
      }
      std::string line;
      std::vector<std::pair<int, std::string>> kernel_heavy;
      for (const Row& r : rows) {
        line += std::format(" | {} ({}) {:.0f}% (sys {:.0f}%) cpu{} sw {}/{} faults {}/{}",
                            r.s->name, r.tid, 100 * (r.user + r.system), 100 * r.system,
                            r.s->cpu, r.voluntary, r.involuntary, r.minor_faults, r.major_faults);
        if (r.system >= kSyscallSampleShare) {
          kernel_heavy.emplace_back(r.tid, r.s->name);
        }
      }
      ITC_LOG_INFO("thread cpu: process {:.0f}% of a core, {} threads{}{}", 100 * process,
                   current.size(), machine, line);
      // Sampled after the totals are logged (0.1 s a thread).
      for (const auto& [tid, name] : kernel_heavy) {
        ITC_LOG_INFO("thread cpu: {} ({}) system calls: {}", name, tid, SampleSyscalls(tid, 25));
      }
      previous = std::move(current);
    }
  }

  std::thread thread_;
  std::mutex mutex_;
  std::condition_variable wake_;
  bool stop_ = false;
};

ThreadCpu* g_thread_cpu = nullptr;

}  // namespace

namespace debug {

void ThreadCpu_Start() {
  if (!ITC_FLAG(log_thread_cpu) || g_thread_cpu) {
    return;
  }
  g_thread_cpu = new ThreadCpu();
  g_thread_cpu->Start();
}

void ThreadCpu_Stop() {
  if (g_thread_cpu) {
    g_thread_cpu->Stop();
    delete g_thread_cpu;
    g_thread_cpu = nullptr;
  }
}

}  // namespace debug

#endif
