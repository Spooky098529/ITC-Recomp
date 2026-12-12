// Logs what blinks in a UI movie (--log_movie_blinks=<ids>): for the parking
// area's course data card (movie 30), whose overlay flashes periodically.
//
// Just before each update of a listed movie draws, its live tree is walked
// as UiMovie::RestorePose walks it (ui_movies.cpp: the children of the
// GRP, PIC, PRM, SCE, TFM and TXT tags, groups and scenes recursed into),
// and the words the animations write are kept: each node's +12..+80 (the
// transform, the color, +80 visible), a picture's +100..+136, a text's
// +100, +104 and +116..+136, a primitive's +100..+108 and its vertices'
// +0..+28. A word that leaves a value and comes back to it within two
// updates is logged as a blink, with its node's path and tag. Each looping
// animation's wrap (its time going down) is logged with the update number,
// so blinks can be matched to it. A summary line once a second.

#include "debug/movie_blink_log.h"

#include "base/flags.h"
#include "base/log.h"
#include "guest.h"
#include "schema/tuning_screen.h"
#include "schema/ui_movies_game.h"
#include "ui_movies/game.h"
#include "ui_movies/ui_movies.h"

#include <bit>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <format>
#include <string>
#include <unordered_map>
#include <vector>

ITC_FLAG_STRING(log_movie_blinks, "", "ITC",
                "UI movie ids (comma-separated, e.g. 30 for the parking area's course "
                "data card) whose animated words are logged when they blink: leave a "
                "value and come back to it within two updates; with each looping "
                "animation's wrap (a debugging aid)");

namespace {

constexpr uint32_t kTagGrp = 0x47525000;  // "GRP\0"
constexpr uint32_t kTagPic = 0x50494300;  // "PIC\0"
constexpr uint32_t kTagPrm = 0x50524D00;  // "PRM\0"
constexpr uint32_t kTagSce = 0x53434500;  // "SCE\0"
constexpr uint32_t kTagTfm = 0x54464D00;  // "TFM\0"
constexpr uint32_t kTagTxt = 0x54585400;  // "TXT\0"

struct Word {
  uint32_t address;
  uint32_t node;   // index into Snapshot::nodes
  uint32_t value;
};
struct Node {
  uint32_t address, tag;
  std::string path;
};
struct Snapshot {
  std::vector<Node> nodes;
  std::vector<Word> words;
};

struct MovieState {
  uint32_t id = 0;
  uint64_t updates = 0;
  std::deque<Snapshot> history;  // newest first, at most 4
  std::unordered_map<uint32_t, float> loop_times;  // by slot address
  uint64_t blinks = 0, wraps = 0;
  int lines_this_second = 0;
  std::chrono::steady_clock::time_point second{};
};

std::unordered_map<uint32_t, MovieState> g_movies;  // by movie address
std::vector<uint32_t> g_ids;
bool g_ids_read = false;

std::string TagName(uint32_t tag) {
  std::string s;
  for (int shift = 24; shift >= 8; shift -= 8) {
    s += char((tag >> shift) & 0xFF);
  }
  return s;
}

void AddWords(Snapshot& s, uint32_t node_index, uint32_t node, uint32_t first, uint32_t last) {
  for (uint32_t offset = first; offset <= last; offset += 4) {
    s.words.push_back({node + offset, node_index, guest::LoadU32(node + offset)});
  }
}

// RestorePose's walk over the live tree (only reading).
void Walk(Snapshot& s, uint32_t live, uint32_t group, const std::string& path, int depth) {
  if (depth > 16) {
    return;
  }
  const uint32_t range = group != 0 ? group : live;
  const schema::UiMovieNode r(range);
  const int32_t first = int32_t(guest::LoadU32(r.width_address()));
  const int32_t count = int32_t(guest::LoadU32(r.height_address()));
  if (count < 0 || count > 4096) {
    return;
  }
  for (int32_t i = first + count - 1; i >= first; i--) {
    const uint32_t node = ui_movies::Child(live, uint32_t(i));
    const uint32_t tag = schema::UiMovieNode(node).tag();
    if (tag != kTagGrp && tag != kTagPic && tag != kTagPrm && tag != kTagSce && tag != kTagTfm &&
        tag != kTagTxt) {
      continue;
    }
    const uint32_t index = uint32_t(s.nodes.size());
    std::string child_path = std::format("{}/{}", path, i);
    s.nodes.push_back({node, tag, child_path});
    AddWords(s, index, node, 12, 80);
    switch (tag) {
      case kTagGrp:
        Walk(s, live, node, child_path, depth + 1);
        break;
      case kTagSce:
        Walk(s, node, 0, child_path, depth + 1);
        break;
      case kTagPic:
        AddWords(s, index, node, 100, 136);
        break;
      case kTagTxt:
        AddWords(s, index, node, 100, 104);
        AddWords(s, index, node, 116, 136);
        break;
      case kTagPrm: {
        AddWords(s, index, node, 100, 108);
        const uint32_t vertices = guest::LoadU32(node + 116);
        for (uint32_t k = 0; k < vertices && k < 64; k++) {
          AddWords(s, index, ui_movies::PrimitiveVertex(node, k), 0, 28);
        }
        break;
      }
      default:
        break;
    }
  }
}

std::string Value(uint32_t v) {
  return std::format("{:08X} ({:g})", v, std::bit_cast<float>(v));
}

bool TakeLine(MovieState& m) {
  if (m.lines_this_second >= 60) {
    return false;
  }
  m.lines_this_second++;
  return true;
}

void ReadIds() {
  g_ids_read = true;
  const std::string& list = ITC_FLAG(log_movie_blinks);
  size_t start = 0;
  while (start < list.size()) {
    size_t end = list.find(',', start);
    if (end == std::string::npos) {
      end = list.size();
    }
    const std::string item = list.substr(start, end - start);
    if (!item.empty()) {
      g_ids.push_back(uint32_t(std::strtoul(item.c_str(), nullptr, 0)));
    }
    start = end + 1;
  }
}

}  // namespace

void debug::MovieBlinkLog_BeforeDraw(uint32_t movie, bool draw_only) {
  if (!g_ids_read) {
    ReadIds();
  }
  if (g_ids.empty()) {
    return;
  }
  // Which listed movie this is (looked up each time: movies are made and
  // freed as screens change).
  uint32_t id = 0;
  bool listed = false;
  for (uint32_t candidate : g_ids) {
    const uint32_t pair = ui_movies::PairsFindKey(ui_movies::kMovieTable, candidate);
    if (pair != 0 && guest::LoadU32(pair) == movie) {
      id = candidate;
      listed = true;
      break;
    }
  }
  if (!listed) {
    return;
  }
  MovieState& m = g_movies[movie];
  if (m.id != id || m.updates == 0) {
    m = MovieState{};
    m.id = id;
    m.second = std::chrono::steady_clock::now();
    ITC_LOG_INFO("movie blinks: movie {} at {:08X} watched", id, movie);
  }
  const uint64_t n = ++m.updates;

  // The looping animations' wraps.
  const uint32_t looping = schema::UiMovie(movie).looping_address();
  const int32_t looping_count = int32_t(int16_t(schema::UiMovieAnimationList(looping).count()));
  for (int32_t i = 0; i < looping_count && i < 32; i++) {
    const uint32_t slot = ui_movies::SlotOf(looping, ui_movies::LinkAt(looping, uint32_t(i)));
    const schema::UiMovieAnimationSlot s(slot);
    const float time = guest::LoadFloat(s.time_address());
    auto it = m.loop_times.find(slot);
    if (it != m.loop_times.end() && time < it->second) {
      m.wraps++;
      if (TakeLine(m)) {
        const uint32_t animation = guest::LoadU32(s.animation_address());
        ITC_LOG_INFO(
            "movie blinks: movie {} update {}{}: looping slot {} (named {}, sub-scene {}, "
            "index {}) wrapped {:g} -> {:g} (length {:g})",
            id, n, draw_only ? " (draw only)" : "", i, int32_t(guest::LoadU32(s.named_address())),
            int32_t(guest::LoadU32(s.sub_scene_address())),
            int32_t(guest::LoadU32(s.index_address())), it->second, time,
            animation != 0 ? guest::LoadFloat(animation + 12) : 0.0f);
      }
    }
    m.loop_times[slot] = time;
  }

  // The tree's words, and the blinks among them.
  Snapshot now;
  Walk(now, schema::UiMovie(movie).live_scene(), 0, "", 0);
  m.history.push_front(std::move(now));
  if (m.history.size() > 4) {
    m.history.pop_back();
  }
  const Snapshot& s0 = m.history[0];
  auto same_shape = [&](const Snapshot& a) {
    if (a.words.size() != s0.words.size()) {
      return false;
    }
    return a.words.empty() || (a.words.front().address == s0.words.front().address &&
                               a.words.back().address == s0.words.back().address);
  };
  if (m.history.size() >= 3 && same_shape(m.history[1]) && same_shape(m.history[2])) {
    const Snapshot& s1 = m.history[1];
    const Snapshot& s2 = m.history[2];
    const bool have_s3 = m.history.size() >= 4 && same_shape(m.history[3]);
    for (size_t w = 0; w < s0.words.size(); w++) {
      const uint32_t v0 = s0.words[w].value, v1 = s1.words[w].value, v2 = s2.words[w].value;
      int length = 0;
      uint32_t before = 0, blink = 0;
      if (v1 != v2 && v0 == v2) {
        length = 1;  // one update off: v2, v1, v2
        before = v2;
        blink = v1;
      } else if (have_s3) {
        const uint32_t v3 = m.history[3].words[w].value;
        if (v2 != v3 && v1 == v2 && v0 == v3) {
          length = 2;  // two updates off: v3, v2, v2, v3
          before = v3;
          blink = v2;
        }
      }
      if (length == 0) {
        continue;
      }
      m.blinks++;
      if (TakeLine(m)) {
        const Word& word = s0.words[w];
        const Node& node = s0.nodes[word.node];
        ITC_LOG_INFO(
            "movie blinks: movie {} updates {}..{}: node {} {} at {:08X}, word +{} "
            "(at {:08X}): {} -> {} for {} update(s) -> back",
            m.id, n - uint64_t(length), n - 1, node.path, TagName(node.tag), node.address,
            word.address >= node.address ? word.address - node.address : 0, word.address,
            Value(before), Value(blink), length);
      }
    }
  }

  const auto now_time = std::chrono::steady_clock::now();
  if (now_time - m.second >= std::chrono::seconds(1)) {
    ITC_LOG_INFO(
        "movie blinks: movie {}: {} updates so far, {} nodes and {} words watched, {} looping; "
        "{} blinks and {} wraps so far",
        m.id, n, s0.nodes.size(), s0.words.size(), looping_count, m.blinks, m.wraps);
    m.second = now_time;
    m.lines_this_second = 0;
  }
}
