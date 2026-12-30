#include "src/log.h"

#include <poll.h>
#include <signal.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <condition_variable>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <exception>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace server {
namespace {

constexpr size_t kMostWaiting = 1 << 20;  // bytes: some 10,000 lines

std::atomic<LogLevel> most_said{LogLevel::kNone};

std::string Line(LogLevel level, const char* text) {
  const std::time_t now = std::time(nullptr);
  std::tm utc{};
  gmtime_r(&now, &utc);
  char when[32];
  std::strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", &utc);
  return std::string(when) + (level == LogLevel::kError ? " error: " : " ") + text + "\n";
}
std::string LeftOut(uint64_t lines) {
  const std::string text = std::to_string(lines) + " lines of this log are left out: it couldn't be "
                           "written fast enough";
  return Line(LogLevel::kError, text.c_str());
}

// How much of it was written: all, unless there's no writing there (the disk
// is full, the pipe closed). Not through stdio: its lock would hold up the
// program's exit while a write waits.
size_t Write(std::string_view text) {
  size_t done = 0;
  while (done < text.size()) {
    const ssize_t wrote = write(STDOUT_FILENO, text.data() + done, text.size() - done);
    if (wrote > 0) {
      done += size_t(wrote);
    } else if (wrote < 0 && errno == EAGAIN) {
      pollfd wait{STDOUT_FILENO, POLLOUT, 0};
      poll(&wait, 1, 1000);
    } else if (wrote == 0 || errno != EINTR) {
      break;
    }
  }
  return done;
}

class Writer {
 public:
  // Never destroyed: its thread may be stuck in a write when the program ends.
  static Writer& Get() {
    static Writer& writer = *new Writer;
    return writer;
  }

  void Add(std::string line) {
    {
      const std::lock_guard held(lock_);
      // Once one is left out the rest are too until the writer comes by, so
      // the gap is in one place.
      if (left_out_ != 0 || waiting_.size() + line.size() > kMostWaiting) {
        left_out_++;
        return;
      }
      waiting_ += line;
    }
    wake_.notify_one();
  }

  bool Flush(std::chrono::milliseconds most) {
    std::unique_lock held(lock_);
    return written_.wait_for(held, most,
                             [this] { return waiting_.empty() && left_out_ == 0 && !writing_; });
  }

 private:
  Writer() {
    // The program's signals are for its main loop, which they wake.
    sigset_t all, before;
    sigfillset(&all);
    pthread_sigmask(SIG_SETMASK, &all, &before);
    std::thread([this] { Run(); }).detach();
    pthread_sigmask(SIG_SETMASK, &before, nullptr);
    std::atexit([] { FlushLog(); });
    static std::terminate_handler usual;
    usual = std::set_terminate([] {
      FlushLog();
      usual();
    });
  }

  void Run() {
    uint64_t lost = 0;  // to a full disk, not said yet
    std::unique_lock held(lock_);
    while (true) {
      wake_.wait(held, [this] { return !waiting_.empty() || left_out_ != 0; });
      std::string text = std::exchange(waiting_, {});
      const uint64_t left_out = std::exchange(left_out_, 0);
      writing_ = true;
      held.unlock();
      if (lost != 0) {
        text.insert(0, LeftOut(lost));
      }
      if (left_out != 0) {
        text += LeftOut(left_out);
      }
      const size_t done = Write(text);
      if (done == text.size()) {
        lost = 0;
      } else {
        lost += left_out + uint64_t(std::count(text.begin() + std::ptrdiff_t(done), text.end(), '\n'));
      }
      held.lock();
      writing_ = false;
      written_.notify_all();
    }
  }

  std::mutex lock_;  // for all below, and never held during a write
  std::condition_variable wake_;
  std::condition_variable written_;
  std::string waiting_;
  uint64_t left_out_ = 0;  // since the last line in `waiting_`
  bool writing_ = false;
};

std::atomic<bool> started{false};

}  // namespace

void SetLogLevel(LogLevel level) { most_said = level; }

void Log(LogLevel level, const char* format, ...) {
  if (level > most_said.load(std::memory_order_relaxed)) {
    return;
  }
  char text[512];
  va_list arguments;
  va_start(arguments, format);
  std::vsnprintf(text, sizeof text, format, arguments);
  va_end(arguments);
  Writer::Get().Add(Line(level, text));
  started = true;
}

bool FlushLog(std::chrono::milliseconds most) { return !started || Writer::Get().Flush(most); }

}  // namespace server
