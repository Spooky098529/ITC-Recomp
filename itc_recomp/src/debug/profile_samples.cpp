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
#include <pthread.h>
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
#ifndef _WIN32
  // The system's name too, for perf and ps (15 characters at most): "game
  // thread 8258DE50" as "game 8258DE50", so the scripts in
  // itc_recomp/tools/ can tell the game's threads apart. Not the process's
  // first thread: its name is the process's (pgrep -x itc).
  if (gettid() == getpid()) {
    return;
  }
  constexpr std::string_view kGame = "game thread ";
  char os_name[16] = {};
  std::string_view shown = name;
  size_t at = 0;
  if (shown.starts_with(kGame)) {
    std::memcpy(os_name, "game ", 5);
    at = 5;
    shown.remove_prefix(kGame.size());
  }
  const size_t m = std::min(shown.size(), sizeof(os_name) - 1 - at);
  std::memcpy(os_name + at, shown.data(), m);
  pthread_setname_np(pthread_self(), os_name);
#endif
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

// The file (text, appended to every 2 s and at exit; version 2):
//   start <local time as the log writes it>   the run's second 0
//   rate <samples a second asked for>
//   exe <base>                                our executable's load address
//   module <base> <size> <name>               each loaded module, once
//   export <base> <rva> <name>                its exported functions
//   thread <id> [<name>]                      a sampled thread, named when known
//   second <s> ticks <n>                      sampling rounds in second s
//   cpu <s> <id> <us>                         a thread's CPU time in second s
//   stack <n> <address> <return address>...   call stack n, written once: the
//                                             instruction pointer, then the
//                                             return addresses found, innermost
//                                             first (at most kDepth in all)
//   k <s> <id> <n> <count>                    samples of stack n
// Addresses and sizes in hex. Waits show as samples on the return of
// ntdll's wait calls, named by its exports. (Version 1 had no stacks, only
// "s <s> <id> <address> <count>" lines.)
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

// The instruction pointer and the return addresses above it.
constexpr int kDepth = 24;
// The stack copied while a thread is stopped, from its stack pointer up:
// enough for kDepth frames of ours (the unwind stops where the copy ends).
constexpr size_t kStackCopy = 32 * 1024;

struct Stack {
  uint32_t thread = 0;
  uint32_t depth = 0;
  uint64_t pc[kDepth] = {};
  bool operator==(const Stack& o) const {
    return thread == o.thread && depth == o.depth &&
           std::memcmp(pc, o.pc, depth * sizeof(uint64_t)) == 0;
  }
};
struct StackHash {
  size_t operator()(const Stack& k) const {
    uint64_t h = k.thread * 0x9E3779B97F4A7C15ull ^ k.depth;
    for (uint32_t i = 0; i < k.depth; i++) {
      h = (h ^ k.pc[i]) * 0x100000001B3ull;
      h ^= h >> 29;
    }
    return size_t(h);
  }
};

struct Second {
  uint32_t ticks = 0;
  std::unordered_map<Stack, uint32_t, StackHash> counts;  // by thread and stack
  std::map<uint32_t, uint64_t> cpu;  // 100 ns units by thread
};

struct Watched {
  HANDLE handle = nullptr;
  uint64_t cpu = 0;  // the last refresh's user + kernel time
  const NT_TIB* tib = nullptr;  // its TEB's start (the stack's bounds), or null
  bool busy = false;
  bool seen = false;  // still in the last snapshot
};

// A loaded module's code and unwind table (.pdata), for the unwind.
struct ModuleCode {
  uintptr_t base = 0, end = 0;
  const RUNTIME_FUNCTION* functions = nullptr;
  uint32_t count = 0;
};

// Thread `handle`'s TEB, whose NT_TIB holds its stack's bounds, or null.
const NT_TIB* TibOf(HANDLE handle) {
  struct BasicInformation {
    LONG exit_status;
    void* teb;
    void* client_id[2];
    ULONG_PTR affinity;
    LONG priority, base_priority;
  };
  using Query = LONG(NTAPI*)(HANDLE, int, void*, ULONG, ULONG*);
  static const auto query = reinterpret_cast<Query>(reinterpret_cast<void*>(
      GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread")));
  BasicInformation info{};
  if (!query || query(handle, 0, &info, sizeof(info), nullptr) < 0) {
    return nullptr;
  }
  return static_cast<const NT_TIB*>(info.teb);
}

// x64 unwinding over a copy of a stopped thread's stack, with each module's
// own unwind table (as RtlVirtualUnwind does, without its lookups, which
// may take locks): run after the thread is let go, under an exception
// handler (a module unloaded since its table was read).
class Unwinder {
 public:
  Unwinder(const std::vector<ModuleCode>& modules, const uint8_t* copy, uint64_t low,
           uint64_t high)
      : modules_(modules), copy_(copy), low_(low), high_(high) {}

  // Fills pc[] from the context: returns how many.
  uint32_t Walk(const CONTEXT& context, uint64_t* pc) {
    std::memcpy(r_, &context.Rax, sizeof(r_));  // Rax to R15, in the unwind codes' order
    rip_ = context.Rip;
    uint32_t n = 0;
    pc[n++] = rip_;
    for (bool first = true; n < uint32_t(kDepth); first = false) {
      const uint64_t rsp = r_[kRsp];
      if (!Step(first) || r_[kRsp] <= rsp || !InModule(rip_)) {
        break;
      }
      pc[n++] = rip_;
    }
    return n;
  }

 private:
  static constexpr int kRsp = 4, kRbp = 5;

  bool Read(uint64_t address, uint64_t& value) const {
    if (address < low_ || address + 8 > high_) {
      return false;
    }
    std::memcpy(&value, copy_ + (address - low_), 8);
    return true;
  }
  bool Pop(int reg) {
    uint64_t v;
    if (!Read(r_[kRsp], v)) {
      return false;
    }
    r_[reg] = v;
    r_[kRsp] += 8;
    return true;
  }
  bool Return() {
    uint64_t v;
    if (!Read(r_[kRsp], v)) {
      return false;
    }
    rip_ = v;
    r_[kRsp] += 8;
    return true;
  }

  const ModuleCode* ModuleOf(uint64_t address) const {
    auto it = std::upper_bound(modules_.begin(), modules_.end(), address,
                               [](uint64_t a, const ModuleCode& m) { return a < m.base; });
    if (it == modules_.begin()) {
      return nullptr;
    }
    --it;
    return address < it->end ? &*it : nullptr;
  }
  bool InModule(uint64_t address) const { return ModuleOf(address) != nullptr; }

  static const RUNTIME_FUNCTION* Lookup(const ModuleCode& m, uint32_t rva) {
    const RUNTIME_FUNCTION* f = m.functions;
    uint32_t lo = 0, hi = m.count;
    while (lo < hi) {
      const uint32_t mid = (lo + hi) / 2;
      if (rva < f[mid].BeginAddress) {
        hi = mid;
      } else if (rva >= f[mid].EndAddress) {
        lo = mid + 1;
      } else {
        return &f[mid];
      }
    }
    return nullptr;
  }

  // One frame up. The innermost frame may be anywhere in its function:
  // in its prolog only the codes already run apply, and in an epilog the
  // rest of the epilog is run instead.
  bool Step(bool first) {
    const ModuleCode* m = ModuleOf(rip_);
    const RUNTIME_FUNCTION* f =
        m && m->functions ? Lookup(*m, uint32_t(rip_ - m->base)) : nullptr;
    if (!f) {
      if (first) {
        return Return();  // a leaf function: nothing pushed
      }
      // No table entry above the first frame: a frame pointer chain, if any.
      const uint64_t rbp = r_[kRbp];
      uint64_t saved, ret;
      if (rbp <= r_[kRsp] || !Read(rbp, saved) || !Read(rbp + 8, ret)) {
        return false;
      }
      r_[kRbp] = saved;
      r_[kRsp] = rbp + 16;
      rip_ = ret;
      return true;
    }
    if (f->UnwindData & 1) {  // an entry that points at another entry
      f = reinterpret_cast<const RUNTIME_FUNCTION*>(m->base + (f->UnwindData & ~1u));
    }
    const uint32_t offset = uint32_t(rip_ - m->base - f->BeginAddress);
    const auto* info = reinterpret_cast<const uint8_t*>(m->base + f->UnwindData);
    if (first && offset >= info[1] && Epilog(m->base, *f)) {
      return true;
    }
    uint32_t prolog_offset = first && offset < info[1] ? offset : UINT32_MAX;
    for (int chain = 0; chain < 32; chain++) {
      const uint8_t flags = info[0] >> 3, codes = info[2];
      const int frame_reg = info[3] & 15;
      const uint64_t frame_offset = uint64_t(info[3] >> 4) * 16;
      const auto* code = reinterpret_cast<const uint16_t*>(info + 4);
      // The frame's base: the frame register's value less its offset once
      // the prolog has set it, else the stack pointer.
      uint64_t frame = r_[kRsp];
      if (frame_reg) {
        bool set = true;
        for (int i = 0; i < codes; i += Slots(code[i])) {
          if ((code[i] >> 8 & 15) == 3 && prolog_offset < (code[i] & 0xFF)) {
            set = false;
          }
        }
        if (set) {
          frame = r_[frame_reg] - frame_offset;
        }
      }
      for (int i = 0; i < codes; i += Slots(code[i])) {
        const uint32_t at = code[i] & 0xFF, op = code[i] >> 8 & 15, op_info = code[i] >> 12;
        if (prolog_offset < at) {
          continue;  // not run yet
        }
        switch (op) {
          case 0:  // UWOP_PUSH_NONVOL
            if (!Pop(int(op_info))) {
              return false;
            }
            break;
          case 1:  // UWOP_ALLOC_LARGE
            r_[kRsp] += op_info == 0 ? uint64_t(code[i + 1]) * 8
                                     : uint64_t(code[i + 1]) | uint64_t(code[i + 2]) << 16;
            break;
          case 2:  // UWOP_ALLOC_SMALL
            r_[kRsp] += uint64_t(op_info) * 8 + 8;
            break;
          case 3:  // UWOP_SET_FPREG
            r_[kRsp] = r_[frame_reg] - frame_offset;
            break;
          case 4:  // UWOP_SAVE_NONVOL
          case 5: {  // UWOP_SAVE_NONVOL_FAR
            const uint64_t at_offset = op == 4 ? uint64_t(code[i + 1]) * 8
                                               : uint64_t(code[i + 1]) | uint64_t(code[i + 2]) << 16;
            uint64_t v;
            if (Read(frame + at_offset, v)) {
              r_[op_info] = v;
            }
            break;
          }
          case 10: {  // UWOP_PUSH_MACHFRAME: an interrupt's frame
            uint64_t ip, sp;
            const uint64_t base = r_[kRsp] + (op_info ? 8 : 0);
            if (!Read(base, ip) || !Read(base + 24, sp)) {
              return false;
            }
            rip_ = ip;
            r_[kRsp] = sp;
            return true;
          }
          default:  // the XMM saves (6, 8, 9): nothing for the integer registers
            break;
        }
      }
      if (!(flags & UNW_FLAG_CHAININFO)) {
        break;
      }
      const auto* chained =
          reinterpret_cast<const RUNTIME_FUNCTION*>(code + ((codes + 1) & ~1));
      info = reinterpret_cast<const uint8_t*>(m->base + chained->UnwindData);
      prolog_offset = UINT32_MAX;
    }
    return Return();
  }

  static int Slots(uint16_t code) {
    switch (code >> 8 & 15) {
      case 1: return (code >> 12) == 0 ? 2 : 3;
      case 4: case 8: return 2;
      case 5: case 9: return 3;
      default: return 1;
    }
  }

  // An epilog from the instruction pointer on (x64 epilogs are only these:
  // add rsp or lea rsp, pops, then ret or a jump out): runs it and answers
  // true, else changes nothing.
  bool Epilog(uintptr_t base, const RUNTIME_FUNCTION& f) {
    uint64_t r[16];
    std::memcpy(r, r_, sizeof(r));
    const auto* p = reinterpret_cast<const uint8_t*>(rip_);
    bool any = false;
    for (int n = 0; n < 24; n++) {
      if (!any && p[0] == 0x48 && p[1] == 0x83 && p[2] == 0xC4) {  // add rsp, imm8
        r[kRsp] += int64_t(int8_t(p[3]));
        p += 4;
      } else if (!any && p[0] == 0x48 && p[1] == 0x81 && p[2] == 0xC4) {  // add rsp, imm32
        int32_t imm;
        std::memcpy(&imm, p + 3, 4);
        r[kRsp] += int64_t(imm);
        p += 7;
      } else if (!any && (p[0] == 0x48 || p[0] == 0x49) && p[1] == 0x8D &&
                 (p[2] & 0x38) == 0x20 && (p[2] & 7) != 4 && (p[2] >> 6 == 1 || p[2] >> 6 == 2)) {
        // lea rsp, [reg + disp]
        const int reg = (p[2] & 7) + (p[0] == 0x49 ? 8 : 0);
        int32_t disp;
        if (p[2] >> 6 == 1) {
          disp = int8_t(p[3]);
          p += 4;
        } else {
          std::memcpy(&disp, p + 3, 4);
          p += 7;
        }
        r[kRsp] = r[reg] + int64_t(disp);
      } else if (p[0] >= 0x58 && p[0] <= 0x5F) {  // pop
        uint64_t v;
        if (!Read(r[kRsp], v)) {
          return false;
        }
        r[p[0] - 0x58] = v;
        r[kRsp] += 8;
        p += 1;
      } else if (p[0] == 0x41 && p[1] >= 0x58 && p[1] <= 0x5F) {  // pop r8-r15
        uint64_t v;
        if (!Read(r[kRsp], v)) {
          return false;
        }
        r[8 + p[1] - 0x58] = v;
        r[kRsp] += 8;
        p += 2;
      } else if (p[0] == 0xC3 || p[0] == 0xC2 || (p[0] == 0xF3 && p[1] == 0xC3)) {
        break;  // ret
      } else if (any && p[0] == 0xE9) {  // a tail call out of the function
        int32_t rel;
        std::memcpy(&rel, p + 1, 4);
        const uint64_t target = reinterpret_cast<uint64_t>(p + 5) + int64_t(rel);
        if (target >= base + f.BeginAddress && target < base + f.EndAddress) {
          return false;
        }
        break;
      } else if (any && (p[0] == 0xFF || (p[0] == 0x48 && p[1] == 0xFF)) &&
                 ((p[0] == 0xFF ? p[1] : p[2]) & 0x38) == 0x20) {  // jmp [..]
        break;
      } else {
        return false;
      }
      any = true;
    }
    std::memcpy(r_, r, sizeof(r));
    return Return();
  }

  const std::vector<ModuleCode>& modules_;
  const uint8_t* copy_;
  uint64_t low_, high_;
  uint64_t r_[16] = {};
  uint64_t rip_ = 0;
};

// The unwind under an exception handler of its own (a function apart, as
// clang catches faults in calls made from a __try, not in its own body).
__declspec(noinline) uint32_t WalkCopy(const std::vector<ModuleCode>& modules,
                                       const uint8_t* copy, uint64_t low, uint64_t high,
                                       const CONTEXT& context, uint64_t* pc) {
  return Unwinder(modules, copy, low, high).Walk(context, pc);
}

uint32_t WalkGuarded(const std::vector<ModuleCode>& modules, const uint8_t* copy,
                     uint64_t low, uint64_t high, const CONTEXT& context, uint64_t* pc) {
  __try {
    return WalkCopy(modules, copy, low, high, context, pc);
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    pc[0] = context.Rip;
    return 1;
  }
}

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
          "# itc profile samples, version 2 (itc_recomp/tools/samples_report.py)\n"
          "start {:04}-{:02}-{:02} {:02}:{:02}:{:02}.{:03}\nrate {}\nexe {:x}\n",
          local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min,
          local.tm_sec, ms.count(), rate, reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)));
    }
    ITC_LOG_INFO("profile samples: {} a second per busy thread, with call stacks, into {}", rate,
                 path_);
    WriteModules();  // the unwind tables from the first round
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
    ITC_LOG_INFO("profile samples: {} stacks written; {} samples had a stack pointer outside "
                 "their thread's stack (no call stack)",
                 stack_ids_.size(), off_stack_);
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
        w.tib = TibOf(w.handle);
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
      context.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
      const BOOL read = GetThreadContext(w.handle, &context);
      // Its stack from the stack pointer up, copied before it runs again:
      // only while the stack pointer is within the stack its TEB gives now
      // (StackLimit to StackBase is committed); a thread on a stack of its
      // own making keeps only its instruction pointer.
      size_t copied = 0;
      if (read && w.tib) {
        const uint64_t limit = reinterpret_cast<uint64_t>(w.tib->StackLimit);
        const uint64_t base = reinterpret_cast<uint64_t>(w.tib->StackBase);
        if (limit <= context.Rsp && context.Rsp < base) {
          copied = std::min<size_t>(kStackCopy, base - context.Rsp);
          std::memcpy(stack_copy_.data(), reinterpret_cast<const void*>(context.Rsp), copied);
        } else {
          off_stack_++;
        }
      }
      ResumeThread(w.handle);
      if (read) {
        Stack stack;
        stack.thread = id;
        stack.depth = WalkGuarded(code_, stack_copy_.data(), context.Rsp, context.Rsp + copied,
                                  context, stack.pc);
        second.counts[stack]++;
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
        Stack frames = key;
        frames.thread = 0;
        auto [found, made] = stack_ids_.try_emplace(frames, uint32_t(stack_ids_.size()));
        if (made) {
          pending_ += std::format("stack {}", found->second);
          for (uint32_t i = 0; i < frames.depth; i++) {
            pending_ += std::format(" {:x}", frames.pc[i]);
          }
          pending_ += '\n';
        }
        pending_ += std::format("k {} {} {} {}\n", s, key.thread, found->second, count);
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
      AddCode(base, entry.modBaseSize);
    }
    CloseHandle(snapshot);
  }

  // The module's unwind table (its exception directory), for the unwind;
  // the table kept in address order.
  void AddCode(uintptr_t base, size_t size) {
    ModuleCode m;
    m.base = base;
    m.end = base + size;
    const auto* image = reinterpret_cast<const uint8_t*>(base);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
      const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
      if (nt->Signature == IMAGE_NT_SIGNATURE &&
          nt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
          nt->OptionalHeader.NumberOfRvaAndSizes > IMAGE_DIRECTORY_ENTRY_EXCEPTION) {
        const IMAGE_DATA_DIRECTORY dir =
            nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
        if (dir.VirtualAddress && dir.Size >= sizeof(RUNTIME_FUNCTION)) {
          m.functions = reinterpret_cast<const RUNTIME_FUNCTION*>(image + dir.VirtualAddress);
          m.count = dir.Size / sizeof(RUNTIME_FUNCTION);
        }
      }
    }
    code_.insert(std::upper_bound(code_.begin(), code_.end(), m,
                                  [](const ModuleCode& a, const ModuleCode& b) {
                                    return a.base < b.base;
                                  }),
                 m);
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
  std::vector<ModuleCode> code_;  // the modules' unwind tables, by address
  uint64_t off_stack_ = 0;  // samples whose stack pointer was outside the TEB's stack
  std::vector<uint8_t> stack_copy_ = std::vector<uint8_t>(kStackCopy);
  std::unordered_map<Stack, uint32_t, StackHash> stack_ids_;  // stacks written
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
