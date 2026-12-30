#include "src/ranks.h"

#include <sqlite3.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <csignal>
#include <fstream>
#include <iterator>
#include <map>
#include <random>
#include <thread>

#include "tests/test.h"

namespace {

using server::PastMatch;
using server::RankedMatch;
using server::Ranks;
using server::net::Key;
using server::net::Record;
using server::net::Tally;
using server::net::Winner;

// A folder of the test's own, gone with it.
struct Folder {
  std::filesystem::path path;
  Folder() {
    uint8_t random[8] = {};
    CHECK(server::net::RandomBytes(random));
    std::string name = "itc_ranks_test_";
    for (const uint8_t byte : random) {
      name += std::to_string(byte) + "_";
    }
    path = std::filesystem::temp_directory_path() / name;
    std::filesystem::create_directory(path);
  }
  ~Folder() {
    std::error_code error;
    std::filesystem::permissions(path, std::filesystem::perms::owner_all, error);
    std::filesystem::remove_all(path, error);
  }
  std::filesystem::path file() const { return path / "ranks.db"; }
};

Key KeyOf(uint32_t n) {
  Key key{};
  for (size_t i = 0; i < 4; i++) {
    key[i] = uint8_t(n >> (8 * i));
  }
  key[31] = 0xAB;
  return key;
}
std::string NameOf(uint32_t n) { return "Player " + std::to_string(n); }

// 2 to 0 for the host by default, half the SP left: 500 points among equals.
RankedMatch Match(uint32_t host, uint32_t guest, Winner winner = Winner::kHost) {
  RankedMatch match;
  match.winner = winner;
  match.racers[0] = {KeyOf(host), NameOf(host), 1, {.rounds = 2, .own_sp = 12000}};
  match.racers[1] = {KeyOf(guest), NameOf(guest), 2, {.rounds = 2, .own_sp = 12000}};
  if (winner != Winner::kDraw) {
    match.racers[size_t(winner)].tally.own_wins = 2;
    match.racers[1 - size_t(winner)].tally.opponent_wins = 2;
  }
  return match;
}

// One number the file gives, by a connection of its own. -1: none.
int64_t Ask(const std::filesystem::path& file, const std::string& sql) {
  sqlite3* db = nullptr;
  sqlite3_stmt* statement = nullptr;
  int64_t number = -1;
  if (sqlite3_open_v2(file.c_str(), &db, SQLITE_OPEN_READWRITE, nullptr) == SQLITE_OK &&
      sqlite3_prepare_v2(db, sql.c_str(), -1, &statement, nullptr) == SQLITE_OK &&
      sqlite3_step(statement) == SQLITE_ROW) {
    number = sqlite3_column_int64(statement, 0);
  }
  sqlite3_finalize(statement);
  sqlite3_close(db);
  return number;
}
bool Change(const std::filesystem::path& file, const std::string& sql) {
  sqlite3* db = nullptr;
  const bool ok = sqlite3_open(file.c_str(), &db) == SQLITE_OK &&
                  sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr) == SQLITE_OK;
  sqlite3_close(db);
  return ok;
}

std::map<std::string, std::string> Contents(const std::filesystem::path& folder) {
  std::map<std::string, std::string> files;
  for (const auto& entry : std::filesystem::directory_iterator(folder)) {
    // SQLite's scratch, and what it makes when it only looks: no data.
    if (entry.path().extension() == ".db-shm" || (entry.is_regular_file() && entry.file_size() == 0)) {
      continue;
    }
    std::ifstream in(entry.path(), std::ios::binary);
    files[entry.path().filename().string()] = {std::istreambuf_iterator<char>(in),
                                               std::istreambuf_iterator<char>()};
  }
  return files;
}

// The file's players are what its matches add up to.
bool AddsUp(const std::filesystem::path& file) {
  return Ask(file, R"(
WITH sides AS (
  SELECT host_key AS key, host_points AS points, winner = 0 AS won FROM matches WHERE NOT undone
  UNION ALL SELECT guest_key, guest_points, winner = 1 FROM matches WHERE NOT undone),
sums AS (SELECT key, sum(points) AS points, sum(won) AS wins, count(*) AS battles
         FROM sides GROUP BY key)
SELECT (SELECT count(*) FROM players) = (SELECT count(*) FROM sums) AND
       (SELECT count(*) FROM players JOIN sums USING (key)
        WHERE players.points = sums.points AND players.wins = sums.wins AND
              players.battles = sums.battles) = (SELECT count(*) FROM sums))") == 1;
}

double Milliseconds(const auto& run) {
  const auto start = std::chrono::steady_clock::now();
  run();
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
      .count();
}

}  // namespace

TEST(ranks_count_and_order) {
  const Folder folder;
  auto ranks = Ranks::Load(folder.file());
  CHECK(ranks);
  CHECK(ranks->size() == 0 && ranks->Board(1, 100).empty());
  CHECK(ranks->Of(KeyOf(1)) == Record{});

  CHECK((ranks->Add(Match(1, 2), 1000) == std::array<uint32_t, 2>{500, 0}));
  CHECK((ranks->Of(KeyOf(1)) == Record{1, 500, 1, 1}));
  CHECK((ranks->Of(KeyOf(2)) == Record{2, 0, 0, 1}));
  // The same points: who got there first.
  CHECK((ranks->Add(Match(4, 3, Winner::kGuest), 1001) == std::array<uint32_t, 2>{0, 500}));
  CHECK((ranks->Of(KeyOf(3)) == Record{2, 500, 1, 1}));
  CHECK(ranks->Of(KeyOf(2)).rank == 3 && ranks->Of(KeyOf(4)).rank == 4);
  // Earning nothing keeps the place among them.
  ranks->Add(Match(1, 2, Winner::kGuest), 1002);
  CHECK((ranks->Of(KeyOf(1)) == Record{1, 500, 1, 2}));
  CHECK((ranks->Of(KeyOf(2)) == Record{3, 500, 1, 2}));

  const auto rows = ranks->Board(2, 2);
  CHECK(ranks->size() == 4 && rows.size() == 2);
  CHECK(rows[0].name == "Player 3" && rows[0].car_maker == 2 && rows[0].record.rank == 2);
  CHECK(rows[0].id == server::net::PlayerId(KeyOf(3)) && rows[1].name == "Player 2");
  CHECK(ranks->Board(0, 1).size() == 1 && ranks->Board(4, 100).size() == 1);
  CHECK(ranks->Board(5, 100).empty() && ranks->Board(0xFFFFFFFF, 100).empty());
}

TEST(ranks_points_by_the_rules) {
  const Folder folder;
  auto ranks = Ranks::Load(folder.file());
  CHECK(ranks);
  // Left before a round was over: the win's 300 at the plain rate.
  RankedMatch left = Match(1, 2);
  left.forfeit = true;
  left.racers[0].tally = left.racers[1].tally = {};
  CHECK((ranks->Add(left, 0) == std::array<uint32_t, 2>{300, 0}));
  CHECK((ranks->Of(KeyOf(2)) == Record{2, 0, 0, 1}));
  // The one ahead left: a round lost by the one who stayed, and one won, at 100% SP.
  left = Match(3, 4, Winner::kGuest);
  left.forfeit = true;
  left.racers[0].tally = {.rounds = 3, .own_wins = 2, .opponent_wins = 1, .own_sp = 54000};
  left.racers[1].tally = {.rounds = 3, .own_wins = 1, .opponent_wins = 2, .own_sp = 36000};
  CHECK((ranks->Add(left, 0) == std::array<uint32_t, 2>{0, 600}));
  // Drawn after the most rounds, one ahead: rounds only, and no win.
  RankedMatch draw = Match(5, 6, Winner::kDraw);
  draw.racers[0].tally = {.rounds = 9, .own_wins = 2, .opponent_wins = 1};
  draw.racers[1].tally = {.rounds = 9, .own_wins = 1, .opponent_wins = 2};
  CHECK((ranks->Add(draw, 0) == std::array<uint32_t, 2>{200, 100}));
  CHECK((ranks->Of(KeyOf(5)) == Record{3, 200, 0, 1}));
  // A finished match is the original's formula, both by their points before it.
  while (ranks->Of(KeyOf(7)).points < 5000) {
    ranks->Add(Match(7, 8), 0);
  }
  const uint32_t ahead = ranks->Of(KeyOf(7)).points;
  const RankedMatch upset = Match(7, 8, Winner::kGuest);
  const auto earned = ranks->Add(upset, 0);
  CHECK(earned[1] == server::net::PointsEarned(upset.racers[1].tally, 0, ahead));
  CHECK(earned[1] == 750 && earned[0] == 0);

  // What can't be isn't counted.
  RankedMatch bad = Match(9, 9);
  CHECK((ranks->Add(bad, 0) == std::array<uint32_t, 2>{}));
  bad = Match(9, 10);
  bad.racers[1].name = "";
  ranks->Add(bad, 0);
  CHECK(ranks->Of(KeyOf(9)) == Record{} && ranks->Of(KeyOf(10)) == Record{});
}

TEST(ranks_kept_over_a_restart) {
  const Folder folder;
  std::vector<server::net::Player> board;
  std::vector<PastMatch> matches;
  {
    auto ranks = Ranks::Load(folder.file());
    CHECK(ranks);
    std::mt19937 random(1);
    for (int i = 0; i < 300; i++) {
      const uint32_t host = random() % 40;
      ranks->Add(Match(host, (host + 1 + random() % 39) % 40, Winner(random() % 3)), 1000 + i);
    }
    CHECK(ranks->Undo(300) && ranks->Undo(5));
    // The name they have now, by the same key.
    RankedMatch renamed = Match(1, 2);
    renamed.racers[0].name = "Night Racer";
    ranks->Add(renamed, 5000);
    board = ranks->Board(1, 1000);
    matches = ranks->Matches("", 1000);
  }
  CHECK(Contents(folder.path).size() == 1);  // closed whole: ranks.db alone
  CHECK(AddsUp(folder.file()));
  auto ranks = Ranks::Load(folder.file());
  CHECK(ranks);
  CHECK(ranks->Board(1, 1000) == board && board.size() == 40);
  const auto again = ranks->Matches("", 1000);
  CHECK(again.size() == 301 && matches.size() == 301);
  for (size_t i = 0; i < again.size(); i++) {
    CHECK(again[i].number == 301 - i && again[i].at == matches[i].at &&
          again[i].names == matches[i].names && again[i].points == matches[i].points &&
          again[i].winner == matches[i].winner && again[i].undone == matches[i].undone);
  }
  CHECK(!ranks->Undo(5));
  ranks->Add(Match(1, 2), 6000);
  CHECK(ranks->Matches("", 1)[0].number == 302);
  CHECK(ranks->Matches("night RACER", 10).size() == 1);
  CHECK(ranks->Matches("Player 1", 3).size() == 3 && ranks->Matches("Nobody", 3).empty());
}

TEST(ranks_undo) {
  const Folder folder;
  auto ranks = Ranks::Load(folder.file());
  CHECK(ranks);
  ranks->Add(Match(1, 2), 0);
  ranks->Add(Match(1, 3), 0);
  ranks->Add(Match(2, 1), 0);
  CHECK(!ranks->Undo(0) && !ranks->Undo(4));
  CHECK(ranks->Undo(2) && !ranks->Undo(2));
  CHECK((ranks->Of(KeyOf(1)) == Record{2, 500, 1, 2}));
  CHECK((ranks->Of(KeyOf(2)) == Record{1, 550, 1, 2}));  // as earned against 1,000
  CHECK(ranks->Of(KeyOf(3)) == Record{} && ranks->size() == 2);  // their only one
  CHECK(ranks->Matches("Player 3", 5).at(0).undone);
  CHECK(ranks->Undo(1) && ranks->Undo(3) && ranks->size() == 0);
  ranks.reset();
  CHECK(AddsUp(folder.file()) && Ask(folder.file(), "SELECT count(*) FROM players") == 0);
}

TEST(ranks_new_name) {
  Folder folder;
  {
    auto ranks = Ranks::Load(folder.file());
    ranks->Add(Match(1, 2), 5);
    const uint64_t changes = ranks->changes();
    ranks->Rename(KeyOf(1), "New Name");
    ranks->Rename(KeyOf(3), "Nobody");
    ranks->Rename(KeyOf(2), " not one");
    CHECK(ranks->changes() == changes);  // nobody's points
    CHECK(ranks->size() == 2 && ranks->Of(KeyOf(3)) == Record{});
  }
  auto ranks = Ranks::Load(folder.file());
  CHECK(ranks.has_value());
  const auto rows = ranks->Board(1, 10);
  CHECK(rows.size() == 2 && rows[0].name == "New Name" && rows[1].name == NameOf(2));
  CHECK(rows[0].record == (Record{1, 500, 1, 1}));
  CHECK(ranks->Matches("", 5)[0].names[0] == NameOf(1));
  CHECK(AddsUp(folder.file()));
  const uint64_t changes = ranks->changes();
  ranks->Add(Match(1, 2), 6);
  CHECK(ranks->Board(1, 1)[0].name == NameOf(1) && ranks->changes() != changes);
  const uint64_t added = ranks->changes();
  CHECK(ranks->Undo(2) && ranks->changes() != added);
}

TEST(ranks_hide_the_banned) {
  const Folder folder;
  auto ranks = Ranks::Load(folder.file());
  CHECK(ranks);
  for (uint32_t i = 0; i < 10; i++) {
    for (uint32_t j = i; j < 10; j++) {
      ranks->Add(Match(i, 100), 0);  // 0 has the most
    }
  }
  CHECK(ranks->size() == 11 && ranks->Of(KeyOf(5)).rank == 6);
  ranks->Hide([](const Key& key) { return key == KeyOf(0) || key == KeyOf(4); });
  CHECK(ranks->size() == 9 && ranks->Of(KeyOf(5)).rank == 4);
  const Record banned = ranks->Of(KeyOf(4));
  CHECK(banned.rank == 0 && banned.points != 0);
  CHECK(ranks->Board(1, 1)[0].name == "Player 1");
  // A match they were in still counts, and they stay hidden.
  ranks->Add(Match(4, 5), 0);
  CHECK(ranks->Of(KeyOf(4)).rank == 0 && ranks->Of(KeyOf(4)).points > banned.points);
  CHECK(ranks->Undo(1) && ranks->size() == 9);
  ranks->Hide({});
  CHECK(ranks->size() == 11 && ranks->Of(KeyOf(4)).rank != 0);
}

TEST(ranks_limits_of_the_screens) {
  const Folder folder;
  { CHECK(Ranks::Load(folder.file())); }
  CHECK(Change(folder.file(), "INSERT INTO players VALUES (x'" + std::string(62, '0') +
                                  "01', 'Old Hand', 0, 9999800, 9999, 12000, 0)"));
  auto ranks = Ranks::Load(folder.file());
  CHECK(ranks);
  Key key{};
  key[31] = 1;
  RankedMatch match = Match(1, 2, Winner::kGuest);
  match.racers[1].key = key;
  CHECK(ranks->Add(match, 0)[1] == 199);
  CHECK((ranks->Of(key) == Record{1, 9'999'999, 9999, 9999}));
  CHECK(ranks->Undo(1) && ranks->Of(key).points == 9'999'800);
}

TEST(ranks_a_bad_file_stops_and_stays) {
  const auto refused = [](const Folder& folder) {
    const auto before = Contents(folder.path);
    CHECK(!Ranks::Load(folder.file()));
    CHECK(Contents(folder.path) == before);
  };
  const auto fill = [](const Folder& folder) {
    auto ranks = Ranks::Load(folder.file());
    CHECK(ranks);
    for (uint32_t i = 0; ranks && i < 500; i++) {
      ranks->Add(Match(i, i + 1), i);
    }
  };
  const auto put = [](const std::filesystem::path& file, const std::string& text) {
    std::ofstream(file, std::ios::binary) << text;
  };
  {
    const Folder folder;
    put(folder.file(), "not a database at all\n");
    refused(folder);
  }
  {
    const Folder folder;  // cut short
    fill(folder);
    std::filesystem::resize_file(folder.file(), std::filesystem::file_size(folder.file()) / 2);
    refused(folder);
  }
  {
    const Folder folder;  // a page overwritten
    fill(folder);
    std::string text = Contents(folder.path)["ranks.db"];
    std::fill_n(text.begin() + 4096 * 4, 4096, 'x');
    put(folder.file(), text);
    refused(folder);
  }
  for (const char* const sql :
       {"PRAGMA user_version = 2", "PRAGMA application_id = 7",
        "UPDATE players SET name = '' WHERE points = 0",
        "PRAGMA ignore_check_constraints = 1; UPDATE players SET points = 99999999",
        "PRAGMA ignore_check_constraints = 1; UPDATE matches SET winner = 7",
        "DROP TABLE matches"}) {
    const Folder folder;
    fill(folder);
    CHECK(Change(folder.file(), sql));
    refused(folder);
  }
  {
    // Newer, and killed before that was in ranks.db itself: only beside it.
    const Folder folder;
    const Folder killed;
    fill(folder);
    sqlite3* db = nullptr;
    CHECK(sqlite3_open(folder.file().c_str(), &db) == SQLITE_OK);
    CHECK(sqlite3_exec(db, "PRAGMA user_version = 2", nullptr, nullptr, nullptr) == SQLITE_OK);
    for (const auto& [name, text] : Contents(folder.path)) {
      put(killed.path / name, text);
    }
    sqlite3_close(db);
    CHECK(Contents(killed.path).size() == 2);
    refused(killed);
  }
  {
    const Folder folder;  // someone else's
    CHECK(Change(folder.file(), "CREATE TABLE things (a)"));
    refused(folder);
  }
  {
    const Folder folder;
    std::filesystem::create_directory(folder.file());
    CHECK(!Ranks::Load(folder.file()));
    CHECK(!Ranks::Load(folder.path / "nowhere" / "ranks.db"));
  }
  if (geteuid() != 0) {
    const Folder folder;
    fill(folder);
    std::filesystem::permissions(folder.file(), std::filesystem::perms::owner_read);
    refused(folder);
  }
  {
    const Folder folder;  // killed right after making it
    put(folder.file(), "");
    CHECK(Ranks::Load(folder.file()));
  }
}

// A child plays thousands of matches a second and says the newest's number
// ten times a second. It's killed at any moment.
TEST(ranks_killed_at_any_moment) {
  const Folder folder;
  std::mt19937 random(7);
  int64_t last = 0;
  for (int run = 0; run < 12; run++) {
    int ends[2];
    CHECK(pipe(ends) == 0);
    std::fflush(stdout);
    const pid_t child = fork();
    if (child == 0) {
      close(ends[0]);
      auto ranks = Ranks::Load(folder.file());
      std::mt19937 player(uint32_t(run) + 1);
      auto wrote = std::chrono::steady_clock::now();
      for (int i = 0; ranks; i++) {
        const uint32_t host = player() % 3000;
        ranks->Add(Match(host, host + 1 + player() % 50, Winner(player() % 3)), i);
        if (i % 5 == 0) {  // all runs' matches fit in the file: AddsUp needs them
          ranks->Undo(ranks->Matches("", 1)[0].number - player() % 100);
          std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        const auto now = std::chrono::steady_clock::now();
        if (now - wrote > std::chrono::milliseconds(100)) {
          wrote = now;
          const int64_t number = int64_t(ranks->Matches("", 1)[0].number);
          if (write(ends[1], &number, sizeof number) != sizeof number) {
            break;
          }
        }
      }
      _exit(1);
    }
    close(ends[1]);
    // From inside the start to several writes in.
    const int lived = run < 4 ? int(random() % 40) : int(random() % 3000);
    std::this_thread::sleep_for(std::chrono::milliseconds(lived));
    CHECK(kill(child, SIGKILL) == 0);
    int status = 0;
    CHECK(waitpid(child, &status, 0) == child && WIFSIGNALED(status));
    std::vector<int64_t> said;
    for (int64_t number; read(ends[0], &number, sizeof number) == sizeof number;) {
      said.push_back(number);
    }
    close(ends[0]);

    auto ranks = Ranks::Load(folder.file());
    CHECK(ranks);
    if (!ranks) {
      return;
    }
    const auto newest = ranks->Matches("", 1);
    const int64_t now = newest.empty() ? 0 : int64_t(newest[0].number);
    ranks.reset();
    CHECK(now >= last && AddsUp(folder.file()));
    // Written once a second: what was said 2 seconds before is there.
    if (said.size() > 20) {
      CHECK(now >= said[said.size() - 21]);
    }
    last = now;
  }
  CHECK(last > 0);
}

// In a child: the limit on file sizes, standing in for a full disk, is the
// whole program's.
TEST(ranks_full_disk) {
  const Folder folder;
  std::fflush(stdout);
  const pid_t child = fork();
  if (child == 0) {
    const auto limit = [](rlim_t bytes) {
      const rlimit most{bytes, RLIM_INFINITY};
      return setrlimit(RLIMIT_FSIZE, &most) == 0;
    };
    std::signal(SIGXFSZ, SIG_IGN);
    int failed = 0;
    {
      auto ranks = Ranks::Load(folder.file());
      failed |= !ranks || !limit(40'000) ? 1 : 0;
      for (uint32_t i = 0; ranks && i < 2000; i++) {
        ranks->Add(Match(i, i + 1), i);
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(1500));
      // Not written, the file still good, and the server goes on.
      failed |= Ask(folder.file(), "SELECT count(*) < 2000 FROM matches") != 1 ? 2 : 0;
      failed |= !AddsUp(folder.file()) ? 4 : 0;
      ranks->Add(Match(1, 2), 1);
      ranks->Undo(3);
      failed |= !limit(RLIM_INFINITY) ? 1 : 0;
      std::this_thread::sleep_for(std::chrono::milliseconds(5000));  // tried again by itself
      failed |= Ask(folder.file(), "SELECT count(*) FROM matches") != 2001 ? 8 : 0;
      failed |= !limit(40'000) ? 1 : 0;
      for (uint32_t i = 0; i < 2000; i++) {
        ranks->Add(Match(i, i + 1), i);
      }
    }  // stopped while it's full
    failed |= !limit(RLIM_INFINITY) || !AddsUp(folder.file()) ? 16 : 0;
    _exit(failed);
  }
  int status = 0;
  CHECK(waitpid(child, &status, 0) == child);
  CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
  if (WIFEXITED(status) && WEXITSTATUS(status) != 0) {
    std::printf("  failed: %d\n", WEXITSTATUS(status));
  }
  auto ranks = Ranks::Load(folder.file());
  CHECK(ranks && ranks->Matches("", 1)[0].number >= 2001);
}

// The owner may look with the sqlite3 command, and hold the file up.
TEST(ranks_file_in_use) {
  const Folder folder;
  auto ranks = Ranks::Load(folder.file());
  CHECK(ranks);
  sqlite3* db = nullptr;
  CHECK(sqlite3_open(folder.file().c_str(), &db) == SQLITE_OK);
  CHECK(sqlite3_exec(db, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr) == SQLITE_OK);
  CHECK(Milliseconds([&] { ranks->Add(Match(1, 2), 0); }) < 100);
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  CHECK(sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr) == SQLITE_OK);
  sqlite3_close(db);
  ranks.reset();
  CHECK(Ask(folder.file(), "SELECT count(*) FROM matches") == 1);
}

TEST(ranks_large_and_bounded) {
  const Folder folder;
  { CHECK(Ranks::Load(folder.file())); }
  // As many players as fit, and matches, but for two.
  CHECK(Change(folder.file(), R"(
WITH RECURSIVE n(i) AS (SELECT 2 UNION ALL SELECT i + 1 FROM n WHERE i < 99999)
INSERT INTO players SELECT CAST(printf('%032d', i) AS BLOB), 'P' || i, 0, i * 7 % 60000, 1, 2, i FROM n)"));
  CHECK(Change(folder.file(), R"(
WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < 99999)
INSERT INTO matches SELECT i, 0, 0, 1, 0, 0, 0, zeroblob(32), 'A', 1, 1, 1, zeroblob(32), 'B', 0, 0, 0 FROM n)"));
  std::optional<Ranks> ranks;
  std::printf("  start: %.0f ms\n", Milliseconds([&] { ranks = Ranks::Load(folder.file()); }));
  CHECK(ranks);
  CHECK(ranks->size() == server::kMostRanked - 2);
  const std::string last = ranks->Board(uint32_t(ranks->size()), 1)[0].name;
  std::array<double, 3> most{};
  std::array<double, 3> sum{};
  constexpr uint32_t kRuns = 500;
  for (uint32_t i = 0; i < kRuns; i++) {
    const std::array<double, 3> took{
        Milliseconds([&] { ranks->Add(Match(i, i + 1), 0); }),
        Milliseconds([&] { ranks->Of(KeyOf(i)); }),
        Milliseconds([&] { ranks->Board(1 + i * 190, 100); })};
    for (size_t j = 0; j < 3; j++) {
      most[j] = std::max(most[j], took[j]);
      sum[j] += took[j];
    }
  }
  std::printf("  ms, average and most: Add %.3f %.3f, Of %.3f %.3f, Board %.3f %.3f\n",
              sum[0] / kRuns, most[0], sum[1] / kRuns, most[1], sum[2] / kRuns, most[2]);
  CHECK(sum[0] / kRuns < 1 && sum[1] / kRuns < 1 && sum[2] / kRuns < 1);
  // Those with points stayed, the last made room.
  CHECK(ranks->size() == server::kMostRanked);
  CHECK(ranks->Of(KeyOf(0)).points == 500 && ranks->Of(KeyOf(kRuns)).battles == 1);
  CHECK(ranks->Board(uint32_t(ranks->size()), 1)[0].name != last);
  CHECK(ranks->Matches("", 1'000'000).size() == server::kMostMatchesKept);
  CHECK(!ranks->Undo(1) && ranks->Undo(99'999 + kRuns));
  ranks.reset();
  CHECK(Ask(folder.file(), "SELECT count(*) FROM matches") == int64_t(server::kMostMatchesKept));
  CHECK(Ask(folder.file(), "SELECT count(*) FROM players") == int64_t(server::kMostRanked) - 1);
}
