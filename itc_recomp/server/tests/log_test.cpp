// src/log.h with nobody reading what it writes: logging never waits, keeps
// its order and says what it left out. In a child, whose output is a pipe.

#include "tests/test.h"

#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "src/log.h"

using namespace std::chrono_literals;

TEST(log_never_waits) {
  constexpr int kLines = 100'000;  // several times what may wait
  int text[2], go[2];
  CHECK(pipe(text) == 0 && pipe(go) == 0);
  std::fflush(stdout);
  const pid_t child = fork();
  if (child == 0) {
    dup2(text[1], STDOUT_FILENO);
    close(text[0]);
    close(text[1]);
    close(go[1]);
    server::SetLogLevel(server::LogLevel::kInfo);
    const auto began = std::chrono::steady_clock::now();
    for (int i = 0; i < kLines; i++) {
      server::Log(server::LogLevel::kInfo, "line %d", i);
    }
    bool good = std::chrono::steady_clock::now() - began < 5s;
    good = !server::FlushLog(100ms) && good;  // nobody reads: it gives up
    char byte;
    (void)!read(go[0], &byte, 1);  // the parent reads now
    good = server::FlushLog() && good;
    server::Log(server::LogLevel::kError, "the last");
    _exit(server::FlushLog() && good ? 0 : 1);
  }
  close(text[1]);
  close(go[0]);
  usleep(300'000);
  // Blocked by now, unless it's slow: then the pipe is only read sooner.
  std::string all;
  char part[4096];
  CHECK(write(go[1], "g", 1) == 1);
  for (ssize_t got; (got = read(text[0], part, sizeof part)) > 0;) {
    all.append(part, size_t(got));
  }
  close(text[0]);
  close(go[1]);
  int status = -1;
  CHECK(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);

  long next = 0, left_out = 0;
  bool order = true, last = false;
  for (size_t at = 0; at < all.size();) {
    const size_t end = all.find('\n', at);
    if (end == std::string::npos) {
      order = false;
      break;
    }
    const std::string line = all.substr(at, end - at);
    at = end + 1;
    order = order && !last && line.size() > 20;
    if (!order) {
      break;
    }
    const std::string said = line.substr(20);  // after the time
    if (said.starts_with("line ")) {
      order = std::atol(said.c_str() + 5) == next++;
    } else if (said.ends_with("fast enough")) {
      const long lines = std::atol(said.c_str() + 7);  // after "error: "
      left_out += lines;
      next += lines;
    } else {
      last = said == "error: the last";
    }
  }
  CHECK(order);
  CHECK(last);
  CHECK(next == kLines);
  CHECK(left_out > 0);
}
