// src/bans.h: the file.

#include <stdlib.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "src/bans.h"
#include "tests/test.h"

using server::Ban;
using server::Bans;

namespace {

struct File {
  File() {
    std::string name = (std::filesystem::temp_directory_path() / "itc_bans_XXXXXX").string();
    CHECK(mkdtemp(name.data()) != nullptr);
    folder = name;
    path = folder / "bans.txt";
  }
  ~File() {
    std::error_code error;
    std::filesystem::remove_all(folder, error);
  }
  std::string Read() const {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
  }
  void Write(const std::string& text) const { std::ofstream(path, std::ios::binary) << text; }
  std::filesystem::path folder;
  std::filesystem::path path;
};

}  // namespace

TEST(bans_kept) {
  const File file;
  auto bans = Bans::Load(file.path);
  CHECK(bans && bans->all().empty());
  CHECK(bans->Add({{1}, 0x05060708, "One Two"}));
  CHECK(bans->Add({{2}, std::nullopt, "Three"}));
  CHECK(bans->Add({{1}, std::nullopt, "New Name"}));  // keeps the address
  const auto again = Bans::Load(file.path);
  CHECK(again && again->all().size() == 2);
  CHECK(again->Has({1}) && again->Has({2}) && !again->Has({3}));
  CHECK(again->HasIp(0x05060708) && !again->HasIp(0) && !again->HasIp(0x05060709));
  CHECK(again->WithName("NEW name").size() == 1 && again->WithName("One Two").empty());
  CHECK(bans->Remove("new NAME"));
  const auto left = Bans::Load(file.path);
  CHECK(left && left->all().size() == 1 && !left->HasIp(0x05060708));
}

TEST(bans_damaged_file) {
  const File file;
  CHECK(Bans::Load(file.path)->Add({{1}, 0x05060708, "One"}));
  const std::string good = file.Read();
  // Cut anywhere, it's refused and left alone.
  for (size_t length = 0; length + 1 < good.size(); length++) {
    file.Write(good.substr(0, length));
    CHECK(!Bans::Load(file.path));
    CHECK(file.Read() == good.substr(0, length));
  }
  const std::string key(64, '0');
  for (const std::string& line : {key + " 1.2.3 A", key + " 1.2.3.256 A", key + " 1.2.3.4.5 A",
                                 key + " 1.2.3.4", key + "0 - A", key + " - ", std::string("x")}) {
    file.Write("itc-server bans 1\n" + line + "\nend\n");
    CHECK(!Bans::Load(file.path));
  }
  file.Write("itc-server bans 1\n" + key + " 1.2.3.4 A\nend\n");
  CHECK(Bans::Load(file.path));
}

TEST(bans_not_saved) {
  const File file;
  auto bans = Bans::Load(file.path);
  std::filesystem::remove_all(file.folder);
  CHECK(!bans->Add({{1}, 5, "One"}));
  CHECK(bans->Has({1}));  // until the server stops
}
