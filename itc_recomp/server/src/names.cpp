#include "src/names.h"

#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <string_view>
#include <thread>
#include <vector>

#include "multiplayer/net/messages.h"
#include "src/log.h"

// The file:
//   itc-server names 1
//   <the public key, 64 hex digits> <the name>     one line a name, in the
//                                                  order they were taken
//   end
// Without the last line it was cut short. A line can be taken out by hand,
// to free a name, while the server is stopped.

namespace server {

namespace {

constexpr std::string_view kFirstLine = "itc-server names 1";
constexpr std::string_view kLastLine = "end";
constexpr size_t kKeyDigits = 2 * std::tuple_size_v<net::Key>;
constexpr uintmax_t kMostFileBytes = (kMostNames + 2) * (kKeyDigits + net::kMostNameBytes + 3);
// New names are saved together when they come faster than this.
constexpr std::chrono::seconds kBetweenSaves{2};
constexpr std::chrono::seconds kBeforeRetry{30};

struct Owner {
  std::string name;  // as it was first written
  net::Key key;
  uint64_t taken = 0;  // counts up
};

std::string Lower(std::string text) {
  for (char& c : text) {
    if (c >= 'A' && c <= 'Z') {
      c = char(c - 'A' + 'a');
    }
  }
  return text;
}

struct List {
  std::map<std::string, Owner> names;                  // by the name in lower case
  std::map<net::Key, std::vector<std::string>> owned;  // each key's, the first taken first
  uint64_t next = 0;

  bool Add(const std::string& name, const net::Key& key) {
    std::string lower = Lower(name);
    if (!names.emplace(lower, Owner{name, key, next}).second) {
      return false;
    }
    next++;
    owned[key].push_back(std::move(lower));
    return true;
  }
};

int Digit(char c) {
  return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

std::optional<Owner> ReadLine(std::string_view line) {
  if (line.size() <= kKeyDigits + 1 || line[kKeyDigits] != ' ') {
    return std::nullopt;
  }
  Owner owner{std::string(line.substr(kKeyDigits + 1)), {}};
  for (size_t i = 0; i < owner.key.size(); i++) {
    const int high = Digit(line[2 * i]);
    const int low = Digit(line[2 * i + 1]);
    if (high < 0 || low < 0) {
      return std::nullopt;
    }
    owner.key[i] = uint8_t(high << 4 | low);
  }
  return net::GoodName(owner.name) ? std::optional(owner) : std::nullopt;
}

// 0, or the number of the first bad line.
size_t ReadList(std::string_view text, List& list) {
  size_t number = 0;
  bool ended = false;
  while (!text.empty()) {
    number++;
    const size_t end = text.find('\n');
    const std::string_view line = text.substr(0, end);
    text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
    if (number == 1) {
      if (line != kFirstLine) {
        return number;
      }
    } else if (ended) {
      if (!line.empty()) {
        return number;
      }
    } else if (line == kLastLine) {
      ended = true;
    } else {
      const auto owner = ReadLine(line);
      if (!owner || list.names.size() >= kMostNames ||
          !list.Add(owner->name, owner->key)) {
        return number;
      }
    }
  }
  return ended ? 0 : number + 1;
}

std::string ListText(const List& list) {
  constexpr char kDigits[] = "0123456789abcdef";
  std::vector<const Owner*> owners;
  for (const auto& [lower, owner] : list.names) {
    owners.push_back(&owner);
  }
  std::sort(owners.begin(), owners.end(),
            [](const Owner* a, const Owner* b) { return a->taken < b->taken; });
  std::string text(kFirstLine);
  text += '\n';
  for (const Owner* const owner : owners) {
    for (const uint8_t byte : owner->key) {
      text += kDigits[byte >> 4];
      text += kDigits[byte & 15];
    }
    text += ' ';
    text += owner->name;
    text += '\n';
  }
  text += kLastLine;
  text += '\n';
  return text;
}

// On the disk before it takes the old one's place, so a power cut leaves one
// or the other whole.
bool Replace(const std::filesystem::path& file, const std::string& text) {
  std::filesystem::path fresh = file;
  fresh += ".new";
  std::FILE* const out = std::fopen(fresh.c_str(), "wb");
  if (out == nullptr) {
    return false;
  }
  bool ok = std::fwrite(text.data(), 1, text.size(), out) == text.size() && std::fflush(out) == 0 &&
            fsync(fileno(out)) == 0;
  ok = std::fclose(out) == 0 && ok;
  std::error_code error;
  if (ok) {
    std::filesystem::rename(fresh, file, error);
    ok = !error;
  }
  if (!ok) {
    std::filesystem::remove(fresh, error);
  }
  return ok;
}

}  // namespace

struct Names::State {
  const std::filesystem::path file;
  mutable std::mutex lock;  // for all below
  std::condition_variable wake;
  List list;
  bool changed = false;
  bool stopping = false;
  bool told_full = false;
  std::thread saver;

  State(std::filesystem::path path, List names) : file(std::move(path)), list(std::move(names)) {
    saver = std::thread([this] { SaveChanges(); });
  }
  ~State() {
    {
      const std::lock_guard held(lock);
      stopping = true;
    }
    wake.notify_one();
    saver.join();
  }

  void SaveChanges() {
    bool failing = false;
    std::unique_lock held(lock);
    while (true) {
      wake.wait(held, [this] { return changed || stopping; });
      if (!changed) {
        return;
      }
      changed = false;
      const std::string text = ListText(list);
      held.unlock();
      const bool saved = Replace(file, text);
      if (saved == failing) {  // once a change, not once a try
        Log(saved ? LogLevel::kInfo : LogLevel::kError, "names: %s %s",
            saved ? "saving works again:" : "can't save, will keep trying:",
            file.filename().string().c_str());
        failing = !saved;
      }
      held.lock();
      if (!saved) {
        changed = true;
        if (stopping) {
          return;
        }
      }
      wake.wait_for(held, saved ? kBetweenSaves : kBeforeRetry, [this] { return stopping; });
    }
  }
};

Names::Names(std::unique_ptr<State> state) : state_(std::move(state)) {}
Names::Names(Names&&) noexcept = default;
Names& Names::operator=(Names&&) noexcept = default;
Names::~Names() = default;

std::optional<Names> Names::Load(const std::filesystem::path& file) {
  const std::string shown = file.filename().string();
  List list;
  std::error_code error;
  const bool there = std::filesystem::exists(file, error);
  if (error) {
    Log(LogLevel::kError, "names: can't look for %s: %s", shown.c_str(), error.message().c_str());
    return std::nullopt;
  }
  if (there) {
    const uintmax_t bytes = std::filesystem::file_size(file, error);
    if (error || bytes > kMostFileBytes) {
      Log(LogLevel::kError, "names: %s %s", shown.c_str(),
          error ? "can't be read" : "is too big to be a names file");
      return std::nullopt;
    }
    std::ifstream in(file, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (!in.is_open() || in.bad() || text.size() != bytes) {
      Log(LogLevel::kError, "names: %s can't be read", shown.c_str());
      return std::nullopt;
    }
    if (const size_t line = ReadList(text, list); line != 0) {
      Log(LogLevel::kError, "names: %s is damaged at line %zu; it was left as it is",
          shown.c_str(), line);
      return std::nullopt;
    }
  }
  // Written back at once: a folder that can't be written shows now, not when
  // the first new player comes.
  if (!Replace(file, ListText(list))) {
    Log(LogLevel::kError, "names: %s can't be written", shown.c_str());
    return std::nullopt;
  }
  return Names(std::make_unique<State>(file, std::move(list)));
}

Names::Claim Names::Take(const std::string& name, const net::Key& key) {
  if (!net::GoodName(name)) {
    return Claim::kBad;
  }
  const std::lock_guard held(state_->lock);
  List& list = state_->list;
  if (const auto found = list.names.find(Lower(name)); found != list.names.end()) {
    return found->second.key == key ? Claim::kOk : Claim::kTaken;
  }
  const auto owned = list.owned.find(key);
  if (owned != list.owned.end() && owned->second.size() >= kMostNamesAKey) {
    // More than one only from a file older than the limit.
    const auto end = owned->second.end() - ptrdiff_t(kMostNamesAKey - 1);
    for (auto oldest = owned->second.begin(); oldest != end; ++oldest) {
      list.names.erase(*oldest);
    }
    owned->second.erase(owned->second.begin(), end);
  } else if (list.names.size() >= kMostNames) {
    if (!state_->told_full) {
      Log(LogLevel::kError, "names: the list is full (%zu): new names are refused", kMostNames);
      state_->told_full = true;
    }
    return Claim::kTaken;
  }
  list.Add(name, key);
  state_->changed = true;
  state_->wake.notify_one();
  return Claim::kOk;
}

size_t Names::size() const {
  const std::lock_guard held(state_->lock);
  return state_->list.names.size();
}

}  // namespace server
