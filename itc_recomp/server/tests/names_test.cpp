#include "src/names.h"

#include <chrono>
#include <fstream>
#include <iterator>
#include <thread>

#include "tests/test.h"

namespace {

using server::Names;
using Claim = Names::Claim;

// A folder of the test's own, gone with it.
struct Folder {
  std::filesystem::path path;
  Folder() {
    uint8_t random[8] = {};
    CHECK(server::net::RandomBytes(random));
    std::string name = "itc_names_test_";
    for (const uint8_t byte : random) {
      name += std::to_string(byte) + "_";
    }
    path = std::filesystem::temp_directory_path() / name;
    std::filesystem::create_directory(path);
  }
  ~Folder() {
    std::error_code error;
    std::filesystem::remove_all(path, error);
  }
  std::filesystem::path file() const { return path / "names.txt"; }
};

server::net::Key KeyOf(uint32_t n) {
  server::net::Key key{};
  for (size_t i = 0; i < 4; i++) {
    key[i] = uint8_t(n >> (8 * i));
  }
  key[31] = 0xAB;
  return key;
}

std::string Contents(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
void Put(const std::filesystem::path& file, const std::string& text) {
  std::ofstream(file, std::ios::binary) << text;
}

std::string Line(const std::string& name) { return std::string(64, 'a') + " " + name + "\n"; }

}  // namespace

TEST(names_first_key_owns) {
  const Folder folder;
  auto names = Names::Load(folder.file());
  CHECK(names);
  CHECK(names->Take("Night Racer", KeyOf(1)) == Claim::kOk);
  CHECK(names->Take("Night Racer", KeyOf(1)) == Claim::kOk);
  CHECK(names->Take("NIGHT racer", KeyOf(1)) == Claim::kOk);
  CHECK(names->Take("night racer", KeyOf(2)) == Claim::kTaken);
  CHECK(names->Take("Other", KeyOf(1)) == Claim::kOk);
  CHECK(names->size() == 2);
}

TEST(names_three_a_key) {
  const Folder folder;
  {
    auto names = Names::Load(folder.file());
    // Not in the alphabet's order, which the file mustn't fall back to.
    CHECK(names->Take("Zed", KeyOf(1)) == Claim::kOk);
    CHECK(names->Take("Mid", KeyOf(1)) == Claim::kOk);
    CHECK(names->Take("Abe", KeyOf(1)) == Claim::kOk);
    CHECK(names->Take("ZED", KeyOf(1)) == Claim::kOk);  // its own already: nothing freed
    CHECK(names->size() == 3);
  }
  auto names = Names::Load(folder.file());
  CHECK(names->Take("Fourth", KeyOf(1)) == Claim::kOk);
  CHECK(names->size() == 3);
  CHECK(names->Take("Mid", KeyOf(2)) == Claim::kTaken);
  CHECK(names->Take("Abe", KeyOf(2)) == Claim::kTaken);
  CHECK(names->Take("Zed", KeyOf(2)) == Claim::kOk);
  CHECK(names->Take("Zed", KeyOf(1)) == Claim::kTaken);  // refused: nothing freed either
  CHECK(names->Take("Mid", KeyOf(1)) == Claim::kOk);
  for (int i = 0; i < 20; i++) {
    CHECK(names->Take("m" + std::to_string(i), KeyOf(1)) == Claim::kOk);
  }
  CHECK(names->size() == 4);
}

TEST(names_from_before_the_limit) {
  const Folder folder;
  Put(folder.file(), "itc-server names 1\n" + Line("A") + Line("B") + Line("C") + Line("D") +
                         Line("E") + "end\n");
  auto names = Names::Load(folder.file());
  CHECK(names);
  CHECK(names->size() == 5);
  server::net::Key key;
  key.fill(0xAA);
  CHECK(names->Take("A", key) == Claim::kOk);
  CHECK(names->Take("F", key) == Claim::kOk);  // D, E and F are left
  CHECK(names->size() == 3);
  CHECK(names->Take("C", KeyOf(1)) == Claim::kOk);
  CHECK(names->Take("D", KeyOf(1)) == Claim::kTaken);
}

TEST(names_bad) {
  const Folder folder;
  auto names = Names::Load(folder.file());
  for (const char* bad : {"", " a", "a ", "a\nb", "a\tb", "sixteen letters!", "caf\xc3\xa9"}) {
    CHECK(names->Take(bad, KeyOf(1)) == Claim::kBad);
  }
  CHECK(names->Take(std::string("a\0b", 3), KeyOf(1)) == Claim::kBad);
  CHECK(names->size() == 0);
}

TEST(names_kept) {
  const Folder folder;
  {
    auto names = Names::Load(folder.file());
    CHECK(names->Take("end", KeyOf(1)) == Claim::kOk);  // the file's own last word
    CHECK(names->Take("~!  \"x\\", KeyOf(2)) == Claim::kOk);
  }
  auto names = Names::Load(folder.file());
  CHECK(names);
  CHECK(names->size() == 2);
  CHECK(names->Take("END", KeyOf(2)) == Claim::kTaken);
  CHECK(names->Take("end", KeyOf(1)) == Claim::kOk);
  CHECK(names->Take("~!  \"x\\", KeyOf(2)) == Claim::kOk);
  CHECK(!std::filesystem::exists(folder.path / "names.txt.new"));
}

TEST(names_saved_while_running) {
  const Folder folder;
  auto names = Names::Load(folder.file());
  CHECK(names->Take("Racer", KeyOf(1)) == Claim::kOk);
  bool saved = false;
  for (int i = 0; i < 500 && !saved; i++) {
    saved = Contents(folder.file()).find(" Racer\n") != std::string::npos;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  CHECK(saved);
}

TEST(names_moved) {
  const Folder folder;
  auto first = Names::Load(folder.file());
  Names names = std::move(*first);
  first.reset();
  CHECK(names.Take("Racer", KeyOf(1)) == Claim::kOk);
}

TEST(names_damaged_left_alone) {
  const Folder folder;
  const std::string good = "itc-server names 1\n" + Line("One") + Line("Two") + "end\n";
  std::string wrong_digit = good;
  wrong_digit[30] = 'g';
  // Every way to cut it short, then the rest.
  std::vector<std::string> damaged;
  for (size_t size = 0; size + 1 < good.size(); size++) {  // only the last newline may go
    damaged.push_back(good.substr(0, size));
  }
  damaged.push_back(wrong_digit);
  damaged.push_back("itc-server names 2\nend\n");
  damaged.push_back(good + "more\n");
  damaged.push_back(good + std::string(4096, '\0'));
  damaged.push_back("itc-server names 1\n" + Line("One") + Line("ONE") + "end\n");
  damaged.push_back("itc-server names 1\n" + Line("sixteen letters!") + "end\n");
  damaged.push_back("itc-server names 1\n" + Line(" x") + "end\n");
  damaged.push_back(std::string(good.size(), '\0'));
  for (const std::string& text : damaged) {
    Put(folder.file(), text);
    CHECK(!Names::Load(folder.file()));
    CHECK(Contents(folder.file()) == text);
  }
  Put(folder.file(), good);
  CHECK(Names::Load(folder.file()));
}

TEST(names_nowhere_to_save) {
  const Folder folder;
  CHECK(!Names::Load(folder.path / "missing" / "names.txt"));
  CHECK(!Names::Load(folder.path));  // a folder
}

TEST(names_full) {
  const Folder folder;
  {
    auto names = Names::Load(folder.file());
    bool all = true;
    for (uint32_t i = 0; i < server::kMostNames; i++) {
      all = names->Take("racer " + std::to_string(i), KeyOf(i)) == Claim::kOk && all;
    }
    CHECK(all);
    CHECK(names->Take("one more", KeyOf(1)) == Claim::kTaken);
    CHECK(names->Take("racer 7", KeyOf(7)) == Claim::kOk);
  }
  const auto names = Names::Load(folder.file());
  CHECK(names);
  CHECK(names && names->size() == server::kMostNames);
}
