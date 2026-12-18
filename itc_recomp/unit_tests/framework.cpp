// See framework.h.

#include "unit_tests/framework.h"

#include "unit_tests/environment.h"

#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <format>
#include <string>
#include <vector>

namespace unit_tests {

namespace {

struct Test {
  const char* name;
  const char* file;
  int line;
  TestFunction function;
};

std::vector<Test>& Tests() {
  static std::vector<Test> tests;
  return tests;
}

struct Current {
  int checks = 0;
  int failures = 0;
  std::vector<std::string> lines;
};
Current* g_current = nullptr;
bool g_verbose = false;

const char* Base(const char* file) {
  const char* slash = std::strrchr(file, '/');
  return slash ? slash + 1 : file;
}

void Record(bool ok, const std::string& message, const char* file, int line) {
  if (!g_current) {
    std::fprintf(stderr, "unit tests: a check outside a test: %s\n", message.c_str());
    return;
  }
  g_current->checks++;
  if (!ok) {
    g_current->failures++;
    g_current->lines.push_back(std::format("  FAIL {}:{}: {}", Base(file), line, message));
  } else if (g_verbose) {
    g_current->lines.push_back(std::format("  ok   {}", message));
  }
}

}  // namespace

Registrar::Registrar(const char* name, const char* file, int line, TestFunction function) {
  Tests().push_back({name, file, line, function});
}

void CheckNear(double a, double b, double tolerance, const std::string& what, const char* file,
               int line) {
  const bool both_nan = std::isnan(a) && std::isnan(b);
  const double diff = std::fabs(a - b);
  const bool ok = both_nan || diff <= tolerance;
  Record(ok, std::format("{}: {:.9g} vs {:.9g} (diff {:.3g}, tolerance {:.3g})", what, a, b, diff,
                         tolerance),
         file, line);
}

void CheckEqBits(double a, double b, const std::string& what, const char* file, int line) {
  const uint64_t x = std::bit_cast<uint64_t>(a), y = std::bit_cast<uint64_t>(b);
  Record(x == y, std::format("{}: {:.17g} ({:016X}) vs {:.17g} ({:016X}), bit for bit", what, a, x,
                             b, y),
         file, line);
}

void CheckEqBits(float a, float b, const std::string& what, const char* file, int line) {
  const uint32_t x = std::bit_cast<uint32_t>(a), y = std::bit_cast<uint32_t>(b);
  Record(x == y,
         std::format("{}: {:.9g} ({:08X}) vs {:.9g} ({:08X}), bit for bit", what, a, x, b, y), file,
         line);
}

void CheckEqU64(uint64_t a, uint64_t b, const std::string& what, const char* file, int line) {
  Record(a == b, std::format("{}: {} vs {}", what, a, b), file, line);
}

void CheckTrue(bool ok, const std::string& what, const char* file, int line) {
  Record(ok, what, file, line);
}

void Fail(const std::string& message, const char* file, int line) {
  Record(false, message, file, line);
}

void Note(const std::string& message) {
  if (g_current) {
    g_current->lines.push_back("  note " + message);
  }
}

int RunTests(int argc, char** argv) {
  std::vector<std::string> filters;
  bool list = false;
  for (int i = 1; i < argc; i++) {
    const std::string arg = argv[i];
    if (arg == "-v" || arg == "--verbose") {
      g_verbose = true;
    } else if (arg == "--list") {
      list = true;
    } else if (arg == "-h" || arg == "--help") {
      std::printf("usage: itc_unit_tests [-v] [--list] [filter...]\n"
                  "  runs the tests whose names contain any filter (none: all)\n");
      return 0;
    } else {
      filters.push_back(arg);
    }
  }
  auto wanted = [&](const Test& t) {
    if (filters.empty()) {
      return true;
    }
    for (const std::string& f : filters) {
      if (std::strstr(t.name, f.c_str())) {
        return true;
      }
    }
    return false;
  };
  if (list) {
    for (const Test& t : Tests()) {
      if (wanted(t)) {
        std::printf("%s  (%s:%d)\n", t.name, Base(t.file), t.line);
      }
    }
    return 0;
  }
  SetUpEnvironment();
  int run = 0, failed = 0, checks = 0;
  const auto start = std::chrono::steady_clock::now();
  for (const Test& t : Tests()) {
    if (!wanted(t)) {
      continue;
    }
    run++;
    Current current;
    g_current = &current;
    BeginTest();
    const auto test_start = std::chrono::steady_clock::now();
    t.function();
    const double ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - test_start)
            .count();
    EndTest();
    g_current = nullptr;
    checks += current.checks;
    const bool ok = current.failures == 0 && current.checks > 0;
    if (!ok) {
      failed++;
    }
    std::printf("%s %s (%d checks, %.1f ms)%s\n", ok ? "PASS" : "FAIL", t.name, current.checks, ms,
                current.checks == 0 ? ": no checks" : "");
    if (!ok || g_verbose) {
      for (const std::string& l : current.lines) {
        std::printf("%s\n", l.c_str());
      }
    }
  }
  const double s =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  std::printf("\n%d tests, %d failed, %d checks, %.2f s\n", run, failed, checks, s);
  if (run == 0) {
    std::printf("no test matched\n");
    return 2;
  }
  return failed == 0 ? 0 : 1;
}

}  // namespace unit_tests
