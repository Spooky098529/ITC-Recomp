#include "src/ranks.h"

#include <sqlite3.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <limits>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <utility>

#include "src/files.h"
#include "src/log.h"

// The board is in memory, used by the server's one thread. What changes also
// goes into a list (Changes), which the writer's thread takes and writes in
// one transaction: a match and both its players are always in the same one, so
// the file agrees with itself whenever the server is killed.

namespace server {

namespace {

// Of the file, in its user_version. A newer server's isn't touched.
constexpr int kVersion = 1;
constexpr int kApplication = 0x49544352;  // "ITCR": the file is ours

// Changes are written together when they come faster than this.
constexpr std::chrono::seconds kBetweenWrites{1};
constexpr std::chrono::seconds kBeforeRetry{5};
// How long someone else's use of the file (the sqlite3 command) is waited for.
constexpr int kBusyMilliseconds = 2000;

constexpr char kTables[] = R"(
CREATE TABLE players (
  key BLOB PRIMARY KEY NOT NULL CHECK (length(key) = 32),
  name TEXT NOT NULL,
  car_maker INTEGER NOT NULL CHECK (car_maker BETWEEN 0 AND 255),
  points INTEGER NOT NULL CHECK (points BETWEEN 0 AND 9999999),
  wins INTEGER NOT NULL CHECK (wins BETWEEN 0 AND battles),
  battles INTEGER NOT NULL CHECK (battles BETWEEN 1 AND 4294967295),
  reached INTEGER NOT NULL CHECK (reached >= 0)  -- the match that gave the points: for ties
) STRICT, WITHOUT ROWID;
CREATE TABLE matches (
  number INTEGER PRIMARY KEY NOT NULL CHECK (number > 0),
  at INTEGER NOT NULL,                                -- seconds since 1970
  course INTEGER NOT NULL,
  rounds INTEGER NOT NULL,
  winner INTEGER NOT NULL CHECK (winner BETWEEN 0 AND 2),  -- 0 host, 1 guest, 2 draw
  forfeit INTEGER NOT NULL CHECK (forfeit IN (0, 1)),      -- the loser left
  undone INTEGER NOT NULL CHECK (undone IN (0, 1)),
  host_key BLOB NOT NULL CHECK (length(host_key) = 32),
  host_name TEXT NOT NULL,
  host_rounds_won INTEGER NOT NULL,
  host_sp INTEGER NOT NULL,                           -- left, summed over the rounds
  host_points INTEGER NOT NULL CHECK (host_points BETWEEN 0 AND 9999999),
  guest_key BLOB NOT NULL CHECK (length(guest_key) = 32),
  guest_name TEXT NOT NULL,
  guest_rounds_won INTEGER NOT NULL,
  guest_sp INTEGER NOT NULL,
  guest_points INTEGER NOT NULL CHECK (guest_points BETWEEN 0 AND 9999999)
) STRICT;
)";
static_assert(net::kMostPoints == 9'999'999, "kTables says it too");
static_assert(int(net::Winner::kHost) == 0 && int(net::Winner::kGuest) == 1 &&
              int(net::Winner::kDraw) == 2);

struct Row {
  net::Key key{};
  uint64_t id = 0;
  std::string name;
  uint8_t car_maker = 0;
  uint32_t points = 0;
  uint32_t wins = 0;
  uint32_t battles = 0;
  uint64_t reached = 0;
};

// Best first. No two are equal.
bool Before(const Row* a, const Row* b) {
  return a->points != b->points     ? a->points > b->points
         : a->reached != b->reached ? a->reached < b->reached
                                    : a->key < b->key;
}

struct Kept {
  PastMatch match;
  std::array<net::Key, 2> keys;
};

struct Changes {
  std::map<net::Key, std::optional<Row>> players;  // none: taken out
  struct Match {
    RankedMatch match;
    std::array<uint32_t, 2> points{};
    int64_t at = 0;
  };
  std::map<uint64_t, Match> matches;
  std::set<uint64_t> undone;
  uint64_t first_match = 0;  // older ones go

  bool empty() const { return players.empty() && matches.empty() && undone.empty(); }

  // Costs what `newer` holds, however much a full disk has left here.
  void Apply(Changes&& newer) {
    for (auto& [key, row] : newer.players) {
      players.insert_or_assign(key, std::move(row));
    }
    matches.merge(newer.matches);  // a number is used once
    undone.merge(newer.undone);
    first_match = std::max(first_match, newer.first_match);
    // Or a disk that stays full would let these grow.
    matches.erase(matches.begin(), matches.lower_bound(first_match));
    undone.erase(undone.begin(), undone.lower_bound(first_match));
  }
};

class Statement {
 public:
  Statement(sqlite3* db, const char* sql) {
    ok_ = sqlite3_prepare_v2(db, sql, -1, &statement_, nullptr) == SQLITE_OK;
  }
  ~Statement() { sqlite3_finalize(statement_); }
  Statement(const Statement&) = delete;
  Statement& operator=(const Statement&) = delete;

  // The next ? in the statement.
  Statement& Bind(int64_t value) {
    return Bound(sqlite3_bind_int64(statement_, ++bound_, value));
  }
  Statement& Bind(const std::string& text) {
    return Bound(sqlite3_bind_text(statement_, ++bound_, text.data(), int(text.size()),
                                   SQLITE_TRANSIENT));
  }
  Statement& Bind(const net::Key& key) {
    return Bound(sqlite3_bind_blob(statement_, ++bound_, key.data(), int(key.size()),
                                   SQLITE_TRANSIENT));
  }
  // One that gives no rows, ready to be bound again.
  bool Run() {
    ok_ = ok_ && sqlite3_step(statement_) == SQLITE_DONE;
    ok_ = sqlite3_reset(statement_) == SQLITE_OK && ok_;
    bound_ = 0;
    return ok_;
  }

  // True for each row. After the last, done() tells it from an error.
  bool Next() {
    const int result = ok_ ? sqlite3_step(statement_) : SQLITE_ERROR;
    done_ = result == SQLITE_DONE;
    return result == SQLITE_ROW;
  }
  bool done() const { return done_; }
  int64_t Number(int column) const { return sqlite3_column_int64(statement_, column); }
  std::string Text(int column) const {
    const auto* const text = sqlite3_column_blob(statement_, column);
    const int bytes = sqlite3_column_bytes(statement_, column);
    return text == nullptr ? std::string() : std::string(static_cast<const char*>(text), bytes);
  }
  std::optional<net::Key> KeyAt(int column) const {
    net::Key key;
    const auto* const bytes = static_cast<const uint8_t*>(sqlite3_column_blob(statement_, column));
    if (bytes == nullptr || size_t(sqlite3_column_bytes(statement_, column)) != key.size()) {
      return std::nullopt;
    }
    std::copy_n(bytes, key.size(), key.begin());
    return key;
  }

 private:
  Statement& Bound(int result) {
    ok_ = ok_ && result == SQLITE_OK;
    return *this;
  }
  sqlite3_stmt* statement_ = nullptr;
  int bound_ = 0;
  bool ok_ = false;
  bool done_ = false;
};

struct Close {
  void operator()(sqlite3* db) const { sqlite3_close(db); }
};
using Database = std::unique_ptr<sqlite3, Close>;

bool Run(sqlite3* db, const char* sql) {
  return sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
}

std::optional<int64_t> NumberFrom(sqlite3* db, const char* sql) {
  Statement statement(db, sql);
  return statement.Next() ? std::optional(statement.Number(0)) : std::nullopt;
}

// All of it or nothing.
bool Write(sqlite3* db, const Changes& changes, std::string& error) {
  const auto write = [&] {
    if (!Run(db, "BEGIN IMMEDIATE")) {
      return false;
    }
    Statement put(db, "INSERT OR REPLACE INTO players VALUES (?, ?, ?, ?, ?, ?, ?)");
    Statement take_out(db, "DELETE FROM players WHERE key = ?");
    for (const auto& [key, row] : changes.players) {
      if (!(row ? put.Bind(key).Bind(row->name).Bind(row->car_maker).Bind(row->points)
                      .Bind(row->wins).Bind(row->battles).Bind(int64_t(row->reached)).Run()
                : take_out.Bind(key).Run())) {
        return false;
      }
    }
    Statement add(db,
                  "INSERT OR REPLACE INTO matches VALUES "
                  "(?, ?, ?, ?, ?, ?, 0, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    for (const auto& [number, change] : changes.matches) {
      const RankedMatch& match = change.match;
      add.Bind(int64_t(number)).Bind(change.at).Bind(match.course)
          .Bind(match.racers[0].tally.rounds).Bind(int64_t(match.winner)).Bind(match.forfeit);
      for (size_t i = 0; i < 2; i++) {
        const RankedMatch::Side& side = match.racers[i];
        add.Bind(side.key).Bind(side.name).Bind(side.tally.own_wins)
            .Bind(int64_t(side.tally.own_sp)).Bind(change.points[i]);
      }
      if (!add.Run()) {
        return false;
      }
    }
    Statement undo(db, "UPDATE matches SET undone = 1 WHERE number = ?");
    for (const uint64_t number : changes.undone) {
      if (!undo.Bind(int64_t(number)).Run()) {
        return false;
      }
    }
    return Statement(db, "DELETE FROM matches WHERE number < ?")
               .Bind(int64_t(changes.first_match)).Run() &&
           Run(db, "COMMIT");
  };
  if (write()) {
    return true;
  }
  error = sqlite3_errmsg(db);
  Run(db, "ROLLBACK");
  return false;
}

// What the match earned one side. Who won is `winner`'s word alone: a match
// drawn after the most rounds, or left by the one ahead, doesn't go by the
// rounds. So the win's 300 is given here, as three rounds more, and
// PointsEarned never sees one.
uint32_t Earned(const RankedMatch& match, size_t racer, uint32_t own, uint32_t opponent) {
  const bool won = match.winner == net::Winner(racer);
  net::Tally tally = match.racers[racer].tally;
  if (match.forfeit) {
    if (!won) {
      return 0;
    }
    if (tally.rounds == 0) {  // won before a round was over: the plain SP rate
      tally = {.rounds = 1};
    }
  }
  tally.own_wins += won ? 3 : 0;
  tally.opponent_wins = std::numeric_limits<uint32_t>::max();
  return std::min(net::PointsEarned(tally, own, opponent), net::kMostPoints - own);
}

}  // namespace

struct Ranks::State {
  // The server's thread only.
  std::map<net::Key, Row> players;
  std::vector<Row*> board;   // in order
  std::vector<Row*> hidden;  // in order too
  std::deque<Kept> matches;  // the oldest first, numbers without gaps
  uint64_t next_match = 1;
  uint64_t change_count = 0;

  Database db;  // the writer's, once it runs
  std::string shown;

  std::mutex lock;  // for all below
  std::condition_variable wake;
  Changes changes;
  bool stopping = false;
  std::thread writer;

  ~State() {
    if (writer.joinable()) {
      {
        const std::lock_guard held(lock);
        stopping = true;
      }
      wake.notify_one();
      writer.join();
    }
  }

  bool Open(const std::filesystem::path& file);
  bool Read();
  void WriteChanges();

  bool Failed(const char* what) const {
    Log(LogLevel::kError, "ranks: %s %s: %s", shown.c_str(), what,
        db ? sqlite3_errmsg(db.get()) : "out of memory");
    return false;
  }
  bool Damaged(const std::string& what) const {
    Log(LogLevel::kError, "ranks: %s is damaged (%s); it was left as it is", shown.c_str(),
        what.c_str());
    return false;
  }

  void Place(std::vector<Row*>& list, Row* row) {
    list.insert(std::lower_bound(list.begin(), list.end(), row, Before), row);
  }
  // Before its points change: they say where it is. Gives the list it was in.
  std::vector<Row*>& Lift(Row* row) {
    for (std::vector<Row*>* const list : {&board, &hidden}) {
      const auto found = std::lower_bound(list->begin(), list->end(), row, Before);
      if (found != list->end() && *found == row) {
        list->erase(found);
        return *list;
      }
    }
    return board;  // a new one
  }

  // At the limit, the last on the board goes for someone new, so that filling
  // it with made-up players costs nobody with points. Banned ones go first.
  void MakeRoom(const RankedMatch& match, Changes& change) {
    size_t wanted = players.size();
    for (const RankedMatch::Side& side : match.racers) {
      wanted += players.contains(side.key) ? 0 : 1;
    }
    for (std::vector<Row*>* const list : {&hidden, &board}) {
      for (size_t i = list->size(); i-- > 0 && wanted > kMostRanked;) {
        const net::Key key = (*list)[i]->key;
        if (key != match.racers[0].key && key != match.racers[1].key) {
          Log(LogLevel::kDebug, "ranks: the board is full: %s goes", (*list)[i]->name.c_str());
          list->erase(list->begin() + ptrdiff_t(i));
          players.erase(key);
          change.players[key] = std::nullopt;
          wanted--;
        }
      }
    }
  }

  void Tell(Changes&& change) {
    {
      const std::lock_guard held(lock);
      changes.Apply(std::move(change));
    }
    wake.notify_one();
  }
};

// Nothing is written before the whole file was found good.
bool Ranks::State::Open(const std::filesystem::path& file) {
  shown = file.filename().string();
  sqlite3* opened = nullptr;
  const int result = sqlite3_open_v2(file.c_str(), &opened,
                                     SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
  db.reset(opened);
  if (result != SQLITE_OK) {
    return Failed("can't be opened");
  }
  // Closing would otherwise write what a killed server left beside the file
  // into it, damaged or not.
  sqlite3_db_config(db.get(), SQLITE_DBCONFIG_NO_CKPT_ON_CLOSE, 1, nullptr);
  sqlite3_busy_timeout(db.get(), kBusyMilliseconds);

  const auto version = NumberFrom(db.get(), "PRAGMA user_version");
  const auto application = NumberFrom(db.get(), "PRAGMA application_id");
  const auto tables = NumberFrom(db.get(), "SELECT count(*) FROM sqlite_schema");
  if (!version || !application || !tables) {
    return Failed("can't be read; it was left as it is");
  }
  const bool fresh = *version == 0 && *application == 0 && *tables == 0;
  if (!fresh) {
    if (*application != kApplication || *version < 1) {
      return Damaged("not a ranks file");
    }
    if (*version > kVersion) {
      Log(LogLevel::kError, "ranks: %s is a newer server's (version %lld, this one knows %d)",
          shown.c_str(), static_cast<long long>(*version), kVersion);
      return false;
    }
    {
      Statement check(db.get(), "PRAGMA integrity_check(1)");
      if (!check.Next()) {
        return Failed("can't be checked");
      }
      if (const std::string answer = check.Text(0); answer != "ok") {
        return Damaged(answer);
      }
    }
    if (!Read()) {
      return false;
    }
  }

  // Killed in here, a new file is still empty at the next start.
  if (!Run(db.get(), "PRAGMA journal_mode = WAL") ||
      !Run(db.get(), "PRAGMA synchronous = NORMAL") || !Run(db.get(), "BEGIN IMMEDIATE") ||
      (fresh && !Run(db.get(), kTables)) ||
      // Written each time: a file or folder that can't be shows now, not
      // after the first match.
      !Run(db.get(), ("PRAGMA application_id = " + std::to_string(kApplication)).c_str()) ||
      !Run(db.get(), ("PRAGMA user_version = " + std::to_string(kVersion)).c_str()) ||
      !Run(db.get(), "COMMIT")) {
    return Failed("can't be written");
  }
  sqlite3_db_config(db.get(), SQLITE_DBCONFIG_NO_CKPT_ON_CLOSE, 0, nullptr);
  writer = std::thread([this] { WriteChanges(); });
  return true;
}

bool Ranks::State::Read() {
  Statement rows(db.get(),
                 "SELECT key, name, car_maker, points, wins, battles, reached FROM players");
  while (rows.Next()) {
    const auto key = rows.KeyAt(0);
    Row row{.name = rows.Text(1),
            .car_maker = uint8_t(rows.Number(2)),
            .points = uint32_t(rows.Number(3)),
            .wins = uint32_t(rows.Number(4)),
            .battles = uint32_t(rows.Number(5)),
            .reached = uint64_t(rows.Number(6))};
    // The numbers' ranges are the table's, which integrity_check checks.
    if (!key || !net::GoodName(row.name)) {
      return Damaged("a player's key or name");
    }
    row.key = *key;
    row.id = net::PlayerId(*key);
    board.push_back(&players.emplace(*key, std::move(row)).first->second);
  }
  if (!rows.done()) {
    return Failed("can't be read");
  }
  std::sort(board.begin(), board.end(), Before);

  Statement past(db.get(),
                 "SELECT number, at, winner, forfeit, undone, host_key, host_name, host_points, "
                 "guest_key, guest_name, guest_points FROM matches ORDER BY number");
  while (past.Next()) {
    const auto host = past.KeyAt(5);
    const auto guest = past.KeyAt(8);
    if (!host || !guest) {
      return Damaged("a match's players");
    }
    Kept kept{{.number = uint64_t(past.Number(0)),
               .at = past.Number(1),
               .names = {past.Text(6), past.Text(9)},
               .points = {uint32_t(past.Number(7)), uint32_t(past.Number(10))},
               .winner = net::Winner(past.Number(2)),
               .forfeit = past.Number(3) != 0,
               .undone = past.Number(4) != 0},
              {*host, *guest}};
    next_match = kept.match.number + 1;
    matches.push_back(std::move(kept));
  }
  return past.done() || Failed("can't be read");
}

void Ranks::State::WriteChanges() {
  bool failing = false;
  std::unique_lock held(lock);
  while (true) {
    wake.wait(held, [this] { return !changes.empty() || stopping; });
    if (changes.empty()) {
      break;
    }
    Changes taken = std::exchange(changes, {});
    held.unlock();
    std::string error;
    const bool written = Write(db.get(), taken, error);
    if (written == failing) {  // once a change, not once a try
      Log(written ? LogLevel::kInfo : LogLevel::kError, "ranks: %s %s%s%s",
          written ? "writing works again:" : "can't write, will keep trying:", shown.c_str(),
          written ? "" : ": ", error.c_str());
      failing = !written;
    }
    held.lock();
    if (!written) {
      taken.Apply(std::move(changes));
      changes = std::move(taken);
      if (stopping) {
        Log(LogLevel::kError, "ranks: %zu matches couldn't be written and are lost",
            changes.matches.size());
        break;
      }
    }
    wake.wait_for(held, written ? kBetweenWrites : kBeforeRetry, [this] { return stopping; });
  }
}

Ranks::Ranks(std::unique_ptr<State> state) : state_(std::move(state)) {}
Ranks::Ranks(Ranks&&) noexcept = default;
Ranks& Ranks::operator=(Ranks&&) noexcept = default;
Ranks::~Ranks() = default;

std::optional<Ranks> Ranks::Load(const std::filesystem::path& file) {
  auto state = std::make_unique<State>();
  if (!state->Open(file)) {
    return std::nullopt;
  }
  return Ranks(std::move(state));
}

namespace {

// What the game's screens have room for: the file counts on.
net::Record RecordOf(const Row& row, uint32_t rank) {
  return {.rank = rank,
          .points = row.points,
          .wins = std::min(row.wins, net::kMostBattles),
          .battles = std::min(row.battles, net::kMostBattles)};
}

}  // namespace

net::Record Ranks::Of(const net::Key& key) const {
  const auto found = state_->players.find(key);
  if (found == state_->players.end()) {
    return {};
  }
  const Row& row = found->second;
  const auto place =
      std::lower_bound(state_->board.begin(), state_->board.end(), &row, Before);
  const bool there = place != state_->board.end() && *place == &row;
  return RecordOf(row, there ? uint32_t(place - state_->board.begin()) + 1 : 0);
}

std::array<uint32_t, 2> Ranks::Add(const RankedMatch& match, int64_t now_seconds) {
  const auto& racers = match.racers;
  // Load would refuse what these would leave in the file.
  if (racers[0].key == racers[1].key || !net::GoodName(racers[0].name) ||
      !net::GoodName(racers[1].name) || match.winner > net::Winner::kDraw ||
      (match.forfeit && match.winner == net::Winner::kDraw)) {
    Log(LogLevel::kError, "ranks: a match that can't be was not counted");
    return {};
  }
  Changes change;
  state_->change_count++;
  state_->MakeRoom(match, change);
  const uint64_t number = state_->next_match++;
  // Both by what they had when the match began.
  const std::array<uint32_t, 2> had{Of(racers[0].key).points, Of(racers[1].key).points};
  std::array<uint32_t, 2> earned{};
  for (size_t i = 0; i < 2; i++) {
    earned[i] = Earned(match, i, had[i], had[1 - i]);
    const auto [found, fresh] = state_->players.try_emplace(racers[i].key);
    Row& row = found->second;
    std::vector<Row*>& list = fresh ? state_->board : state_->Lift(&row);
    if (fresh) {
      row.key = racers[i].key;
      row.id = net::PlayerId(row.key);
    }
    if (fresh || earned[i] != 0) {
      row.reached = number;
    }
    row.name = racers[i].name;
    row.car_maker = racers[i].car_maker;
    row.points += earned[i];
    row.wins += match.winner == net::Winner(i) ? 1 : 0;
    row.battles++;
    state_->Place(list, &row);
    change.players[row.key] = row;
  }
  state_->matches.push_back({{.number = number,
                              .at = now_seconds,
                              .names = {racers[0].name, racers[1].name},
                              .points = earned,
                              .winner = match.winner,
                              .forfeit = match.forfeit},
                             {racers[0].key, racers[1].key}});
  while (state_->matches.size() > kMostMatchesKept) {
    state_->matches.pop_front();
  }
  change.matches[number] = {match, earned, now_seconds};
  change.first_match = state_->matches.front().match.number;
  state_->Tell(std::move(change));
  return earned;
}

void Ranks::Rename(const net::Key& key, const std::string& name) {
  const auto found = state_->players.find(key);
  if (found == state_->players.end() || found->second.name == name || !net::GoodName(name)) {
    return;
  }
  found->second.name = name;
  Changes change;
  change.players[key] = found->second;
  state_->Tell(std::move(change));
}

uint64_t Ranks::changes() const { return state_->change_count; }

std::vector<net::Player> Ranks::Board(uint32_t first, size_t count) const {
  std::vector<net::Player> rows;
  const std::vector<Row*>& board = state_->board;
  for (size_t i = size_t(std::max(first, 1u)) - 1; i < board.size() && rows.size() < count; i++) {
    const Row& row = *board[i];
    rows.push_back({.id = row.id,
                    .name = row.name,
                    .car_maker = row.car_maker,
                    .record = RecordOf(row, uint32_t(i + 1))});
  }
  return rows;
}

size_t Ranks::size() const { return state_->board.size(); }

void Ranks::Hide(const std::function<bool(const net::Key&)>& hidden) {
  state_->board.clear();
  state_->hidden.clear();
  for (auto& [key, row] : state_->players) {
    (hidden && hidden(key) ? state_->hidden : state_->board).push_back(&row);
  }
  std::sort(state_->board.begin(), state_->board.end(), Before);
  std::sort(state_->hidden.begin(), state_->hidden.end(), Before);
}

std::vector<PastMatch> Ranks::Matches(const std::string& name, size_t most) const {
  const std::string lower = Lower(name);
  std::vector<PastMatch> found;
  for (auto kept = state_->matches.rbegin();
       kept != state_->matches.rend() && found.size() < most; ++kept) {
    const PastMatch& match = kept->match;
    if (lower.empty() || Lower(match.names[0]) == lower || Lower(match.names[1]) == lower) {
      found.push_back(match);
    }
  }
  return found;
}

bool Ranks::Undo(uint64_t number) {
  const auto kept = std::lower_bound(
      state_->matches.begin(), state_->matches.end(), number,
      [](const Kept& a, uint64_t b) { return a.match.number < b; });
  if (kept == state_->matches.end() || kept->match.number != number || kept->match.undone) {
    return false;
  }
  kept->match.undone = true;
  state_->change_count++;
  Changes change;
  change.undone.insert(number);
  for (size_t i = 0; i < 2; i++) {
    const auto found = state_->players.find(kept->keys[i]);
    if (found == state_->players.end()) {  // made room for someone
      continue;
    }
    Row& row = found->second;
    std::vector<Row*>& list = state_->Lift(&row);
    // The limits: someone who made room and came back has less than they had.
    row.points -= std::min(row.points, kept->match.points[i]);
    row.battles--;
    row.wins -= kept->match.winner == net::Winner(i) && row.wins != 0 ? 1 : 0;
    row.wins = std::min(row.wins, row.battles);
    if (row.battles == 0) {  // as if they never played
      change.players[row.key] = std::nullopt;
      state_->players.erase(found);
    } else {
      state_->Place(list, &row);
      change.players[row.key] = row;
    }
  }
  change.first_match = state_->matches.front().match.number;
  state_->Tell(std::move(change));
  return true;
}

}  // namespace server
