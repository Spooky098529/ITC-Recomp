#include "tests/test.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace tests {
namespace {
struct Test {
  const char* name;
  void (*run)();
};
std::vector<Test>& All() {
  static std::vector<Test> all;
  return all;
}
int checks = 0;
int failed = 0;
}  // namespace

Registrar::Registrar(const char* name, void (*run)()) { All().push_back({name, run}); }

void Check(bool ok, const char* what, const char* file, int line) {
  checks++;
  if (!ok) {
    failed++;
    std::printf("  %s:%d: %s\n", file, line, what);
  }
}
}  // namespace tests

// Arguments: run only the tests whose names contain any of them.
int main(int argc, char** argv) {
  int ran = 0;
  int bad = 0;
  for (const auto& test : tests::All()) {
    bool wanted = argc < 2;
    for (int i = 1; i < argc; i++) {
      wanted = wanted || std::strstr(test.name, argv[i]) != nullptr;
    }
    if (!wanted) {
      continue;
    }
    const int checks = tests::checks;
    const int failed = tests::failed;
    test.run();
    const bool ok = tests::failed == failed && tests::checks != checks;
    std::printf("%s %s (%d checks)\n", ok ? "PASS" : "FAIL", test.name, tests::checks - checks);
    ran++;
    bad += ok ? 0 : 1;
  }
  std::printf("%d tests, %d failed\n", ran, bad);
  return ran == 0 || bad != 0 ? 1 : 0;
}
