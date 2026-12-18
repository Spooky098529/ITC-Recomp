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
// so blinks can be matched to it. Then, during that update's draw, every
// quad the movie hands to the renderer (RecordQuad: texture, blend mode,
// clip, and the vertices' position, color and texture coordinate words) is
// kept, and a quad that blinks the same way, or a change in the number
// drawn, is logged: the tree steady and the quads blinking puts the fault
// in the draw; both steady puts it in the renderer. A summary line once a
// second.

#include "debug/movie_blink_log.h"

#include "base/flags.h"
#include "base/log.h"
#include "guest.h"
#include "schema/tuning_screen.h"
#include "schema/ui_movies.h"
#include "schema/ui_movies_game.h"
#include "ui_movies/game.h"
#include "ui_movies/ui_movies.h"

#include <bit>
#include <chrono>
#include <cmath>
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
  // The quads the movie's draw recorded (RecordQuad), newest first, at most 4.
  std::deque<std::vector<std::vector<uint32_t>>> quad_history;
  uint64_t quad_blinks = 0;
  int lines_this_second = 0;
  std::chrono::steady_clock::time_point second{};
};

std::unordered_map<uint32_t, MovieState> g_movies;  // by movie address
// The watched movie drawing now (between BeforeDraw and AfterDraw), and the
// quads recorded so far in its draw.
MovieState* g_drawing = nullptr;
uint64_t g_drawing_update = 0;
std::vector<std::vector<uint32_t>> g_quads;

// A recorded quad's words: 0 textured, 1 texture, 2 blend mode, 3 clipped,
// 4 and 5 the clip rectangle, 6 the vertex count, then each vertex's x, y,
// z, color, u, v.
std::string QuadWordName(size_t i) {
  static const char* kHead[] = {"textured", "texture", "blend mode", "clipped",
                                "clip 0-1", "clip 2-3", "vertex count"};
  if (i < 7) {
    return kHead[i];
  }
  static const char* kVertex[] = {"x", "y", "z", "color", "u", "v"};
  return std::format("vertex {} {}", (i - 7) / 6, kVertex[(i - 7) % 6]);
}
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
  g_drawing = nullptr;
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
  // Nodes the draw skips (DrawNode: invisible, +80 = 0, or a scale, +28 or
  // +32, near zero) this update and not the last, or the reverse.
  if (m.history.size() >= 2 && m.history[1].words.size() == s0.words.size()) {
    const Snapshot& s1 = m.history[1];
    auto skipped = [](const Snapshot& s, size_t node_first_word) {
      // +28, +32 and +80 are words 4, 5 and 17 of the node's +12..+80.
      const float sx = std::bit_cast<float>(s.words[node_first_word + 4].value);
      const float sy = std::bit_cast<float>(s.words[node_first_word + 5].value);
      const uint32_t visible = s.words[node_first_word + 17].value;
      return visible == 0 || std::fabs(sx) < 1e-4f || std::fabs(sy) < 1e-4f;
    };
    uint32_t last_node = ~0u;
    for (size_t w = 0; w < s0.words.size(); w++) {
      if (s0.words[w].node == last_node) {
        continue;
      }
      last_node = s0.words[w].node;
      if (s0.words[w].address != s0.nodes[last_node].address + 12) {
        continue;
      }
      const bool now_skipped = skipped(s0, w), was_skipped = skipped(s1, w);
      if (now_skipped != was_skipped && TakeLine(m)) {
        const Node& node = s0.nodes[last_node];
        ITC_LOG_INFO(
            "movie blinks: movie {} update {}: node {} {} at {:08X} {} (scale {:g} {:g}, "
            "visible {})",
            m.id, n, node.path, TagName(node.tag), node.address,
            now_skipped ? "now skipped" : "drawn again",
            std::bit_cast<float>(s0.words[w + 4].value), std::bit_cast<float>(s0.words[w + 5].value),
            s0.words[w + 17].value);
      }
    }
  }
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
        "{} blinks, {} quad blinks and {} wraps so far; {} quads drawn last update",
        m.id, n, s0.nodes.size(), s0.words.size(), looping_count, m.blinks, m.quad_blinks,
        m.wraps, m.quad_history.empty() ? 0 : m.quad_history.front().size());
    m.second = now_time;
    m.lines_this_second = 0;
  }
  g_drawing = &m;
  g_drawing_update = n;
  g_quads.clear();
}

void debug::MovieBlinkLog_Quad(uint32_t quad, bool textured) {
  if (g_drawing == nullptr) {
    return;
  }
  const schema::UiMovieQuad q(quad);
  std::vector<uint32_t> words = {textured ? 1u : 0u,
                                 textured ? q.texture() : 0u,
                                 q.blend_mode(),
                                 q.clipped(),
                                 q.clipped() != 0 ? (uint32_t(q.clip_0()) << 16) | q.clip_1() : 0u,
                                 q.clipped() != 0 ? (uint32_t(q.clip_2()) << 16) | q.clip_3() : 0u,
                                 q.vertex_count()};
  for (uint32_t i = 0; i < q.vertex_count() && i < 64; i++) {
    // The vertex the recorder draws: x, y, z, the color (the alpha and the
    // low bytes of the quad's colors), u and v (textured quads only).
    const schema::UiMovieQuadPosition position(q.positions() + 16 * i);
    const schema::UiMovieQuadColor color(q.colors() + 16 * i);
    words.push_back(std::bit_cast<uint32_t>(position.x()));
    words.push_back(std::bit_cast<uint32_t>(position.y()));
    words.push_back(std::bit_cast<uint32_t>(position.z()));
    words.push_back((uint32_t(color.alpha()) << 24) | (uint32_t(color.red_low()) << 16) |
                    (uint32_t(color.green_low()) << 8) | color.blue_low());
    const schema::UiMovieQuadCoord uv(q.coords() + 16 * i);
    words.push_back(textured ? std::bit_cast<uint32_t>(uv.u()) : 0u);
    words.push_back(textured ? std::bit_cast<uint32_t>(uv.v()) : 0u);
  }
  g_quads.push_back(std::move(words));
}

void debug::MovieBlinkLog_AfterDraw(uint32_t movie) {
  if (g_drawing == nullptr) {
    return;
  }
  MovieState& m = *g_drawing;
  g_drawing = nullptr;
  const uint64_t n = g_drawing_update;
  m.quad_history.push_front(std::move(g_quads));
  g_quads.clear();
  if (m.quad_history.size() > 4) {
    m.quad_history.pop_back();
  }
  if (m.quad_history.size() < 3) {
    return;
  }
  const auto& q0 = m.quad_history[0];
  const auto& q1 = m.quad_history[1];
  const auto& q2 = m.quad_history[2];
  if (q0.size() != q1.size() || q1.size() != q2.size()) {
    if (TakeLine(m)) {
      ITC_LOG_INFO("movie blinks: movie {} update {}: quads drawn {} -> {} -> {}", m.id, n,
                   q2.size(), q1.size(), q0.size());
    }
    m.quad_blinks++;
    // The quads with no equal quad in the other list, from both lists
    // (this update's and the last), each with its full state.
    auto describe = [](const std::vector<uint32_t>& quad) {
      std::string d = std::format(
          "textured {} texture {:08X} blend mode {} clipped {} clip {:08X} {:08X} vertices {}",
          quad[0], quad[1], quad[2], quad[3], quad[4], quad[5], quad[6]);
      for (size_t v = 0; v * 6 + 7 + 5 < quad.size(); v++) {
        const uint32_t* w = &quad[7 + 6 * v];
        d += std::format("; ({:g}, {:g}, {:g}) color {:08X} uv ({:g}, {:g})",
                         std::bit_cast<float>(w[0]), std::bit_cast<float>(w[1]),
                         std::bit_cast<float>(w[2]), w[3], std::bit_cast<float>(w[4]),
                         std::bit_cast<float>(w[5]));
      }
      return d;
    };
    auto unmatched = [&](const std::vector<std::vector<uint32_t>>& from,
                         const std::vector<std::vector<uint32_t>>& in, const char* which) {
      std::vector<bool> used(in.size(), false);
      for (size_t i = 0; i < from.size(); i++) {
        bool found = false;
        for (size_t k = 0; k < in.size(); k++) {
          if (!used[k] && in[k] == from[i]) {
            used[k] = true;
            found = true;
            break;
          }
        }
        if (!found && from[i].size() >= 7 && TakeLine(m)) {
          ITC_LOG_INFO("movie blinks: movie {} update {}: only in {} list, quad {} of {}: {}",
                       m.id, n, which, i, from.size(), describe(from[i]));
        }
      }
    };
    unmatched(q1, q0, "the last update's");
    unmatched(q0, q1, "this update's");
    return;
  }
  const bool have_q3 = m.quad_history.size() >= 4 && m.quad_history[3].size() == q0.size();
  for (size_t i = 0; i < q0.size(); i++) {
    int length = 0;
    const std::vector<uint32_t>* before = nullptr;
    const std::vector<uint32_t>* blink = nullptr;
    if (q1[i] != q2[i] && q0[i] == q2[i]) {
      length = 1;
      before = &q2[i];
      blink = &q1[i];
    } else if (have_q3) {
      const auto& q3 = m.quad_history[3];
      if (q2[i] != q3[i] && q1[i] == q2[i] && q0[i] == q3[i]) {
        length = 2;
        before = &q3[i];
        blink = &q2[i];
      }
    }
    if (length == 0) {
      continue;
    }
    m.quad_blinks++;
    if (!TakeLine(m)) {
      continue;
    }
    std::string changes;
    if (before->size() != blink->size()) {
      changes = std::format(" {} words -> {}", before->size(), blink->size());
    } else {
      int listed = 0;
      for (size_t w = 0; w < before->size() && listed < 12; w++) {
        if ((*before)[w] != (*blink)[w]) {
          changes += std::format("; {} {:08X} -> {:08X}", QuadWordName(w), (*before)[w],
                                 (*blink)[w]);
          listed++;
        }
      }
    }
    ITC_LOG_INFO(
        "movie blinks: movie {} updates {}..{}: quad {} of {} (texture {:08X}, blend mode {}) "
        "for {} update(s){}",
        m.id, n - uint64_t(length), n - 1, i, q0.size(), (*before)[1], (*before)[2], length,
        changes);
  }
}
