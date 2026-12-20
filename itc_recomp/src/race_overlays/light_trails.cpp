// The light trails under --delta_time (light_trails.h; docs/delta-time.md,
// "The light trails").

#include "race_overlays/light_trails.h"

#include "base/fmadds.h"
#include "base/flags.h"
#include "base/int_hash.h"
#include "base/log.h"
#include "frame_pacing/game_messages.h"
#include "guest.h"
#include "lifted/lifted.h"
#include "race_overlays/race_overlays.h"
#include "schema/race_overlays.h"
#include "sprites/sprites.h"
#include "sprites/world_sprites.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstring>
#include <deque>
#include <memory>
#include <unordered_map>
#include <vector>

ITC_FLAG_BOOL(log_light_trails, false, "ITC",
              "Log the first car's light trail on every race pass (with --delta_time: its own "
              "ring's count, front gap to the light, share and summed opacity; without: the "
              "game's ring once a tick), and a summary once a second");

namespace race_overlays::light_trails {

namespace {

using G = schema::RaceOverlaysGlobals;

// The ring has no fixed room: a particle lives the table's 15 ticks and
// every pass emits one, so a trail holds about 15 / (a pass's share of a
// tick) of them: 30 at 60 fps, 72 at 144, about 650 at 1,300.
// A light moving more than this a tick (450 m/s) jumped (a reset, a camera
// cut to another car's model): the trail starts again.
constexpr float kTeleportPerTick = 15.0f;
// The sprite list's room: Record draws a longer trail in lists of this many.
constexpr uint32_t kListQuads = 500;

struct Particle {
  float pos[3];       // drawn position, jitter included
  float jitter[2];    // the emit's x and z jitter (logging: the light's line)
  float age;          // ticks since the emit, 0 at it
  float weight;       // the share of a tick this emit stands for, (0, 2]
  float most_alpha;   // as ParticlesB::Emit's +112
  float dither;       // the alpha byte's fixed dither, [0, 1)
  uint8_t pick_a, pick_b;
};

struct Trail {
  std::deque<Particle> ring;  // oldest first
  int count = 0;              // ring.size()
  uint32_t overlays = 0;
  int32_t light = -1;  // model point 4 + light
  float lamp_prev[3] = {};
  bool have_prev = false;
  float moved_tick[3] = {};  // the light's last motion a tick (the game's +2800)
  double factor = 80.0;      // the vehicle's +6256 at the latest logic pass
  uint32_t seed = 0, serial = 0;
  uint32_t emit_mark = 0, age_mark = 0;
  uint32_t cleared_mark = 0;  // the logic pass ParticlesB::Reset emptied it on
  float axis_r[3] = {1.0f, 0.0f, 0.0f}, axis_u[3] = {0.0f, 1.0f, 0.0f};
  // Logging.
  uint32_t teleports = 0;
  int last_n = 0;
  float last_speed = 0.0f;
};

std::unordered_map<uint32_t, std::unique_ptr<Trail>, base::IntHash> g_trails;
uint32_t g_logic_serial = 1;
uint32_t g_declined = 0;
bool g_logged = false;
bool g_record_logged = false;  // --log_light_trails: the draw side, once a pass

uint32_t SeedFor(uint32_t effect) {
  return uint32_t(base::MixBits(uint64_t(effect) * 0x9E3779B97F4A7C15ull));
}

void Restart(Trail& t, uint32_t effect) {
  t.ring.clear();
  t.count = 0;
  t.have_prev = false;
  std::fill(std::begin(t.moved_tick), std::end(t.moved_tick), 0.0f);
  t.seed = SeedFor(effect);
  t.serial = 0;
}

Trail& TrailFor(uint32_t effect) {
  std::unique_ptr<Trail>& slot = g_trails[effect];
  if (!slot) {
    slot = std::make_unique<Trail>();
    Restart(*slot, effect);
  }
  return *slot;
}

Particle& At(Trail& t, int n) { return t.ring[size_t(n)]; }
const Particle& At(const Trail& t, int n) { return t.ring[size_t(n)]; }

// fctiwz on a value in range (the trail's alphas are small and finite).
int32_t Truncate(double value) {
  if (!(value > double(INT32_MIN)) || !(value < double(INT32_MAX))) {
    return 0;
  }
  return int32_t(value);
}

struct Table {
  int32_t life = 0;
  float size = 0.0f, alpha = 0.0f;
  uint32_t fade_ticks = 0;
};
bool ReadTable(uint32_t effect, Table* table) {
  const uint32_t params = schema::ParticlesB(effect).params().address;
  if (params == 0) {
    return false;
  }
  const schema::OverlayParams p(params);
  table->life = int32_t(p.life());
  table->size = p.size();
  table->alpha = p.alpha();
  table->fade_ticks = p.fade_ticks();
  return table->life > 0 && table->life < 10000;
}

// The alpha byte ParticlesB::Update gives a particle of `age` ticks: its
// integer life (the table's less the updates it has had: 15 at the emit, 14
// after its first update) and the fade from it, truncated as the original
// (fctiwz). It steps once a tick, so it isn't drawn: summed over a life it's
// the 30 fps trail's brightness (24 byte-ticks at factor 80), which AlphaAt
// is scaled to.
int32_t ByteAt(const Particle& p, const Table& table) {
  const int32_t life = std::max(table.life - int32_t(std::ceil(p.age - 1e-4f)), 0);
  const double most = p.most_alpha;
  double alpha = most;
  if (table.fade_ticks > uint32_t(life)) {
    double fade = float(1.0 / double(float(double(table.fade_ticks))));
    fade = float(fade * double(float(double(life))));
    alpha = float(fade * most);
  }
  alpha = std::clamp(alpha, 0.0, std::max(most, 0.0));
  return Truncate(alpha);
}

// The alpha from the particle's continuous age, so it changes every pass
// at any frame rate: the most while its life (the table's less its age) is
// at least the fade's ticks, then down in a line to 0 at the end of its
// life. Scaled so its integral over a life equals the byte-ticks the 30 fps
// trail draws (ByteAt at ages 0, 1, ..., life - 1), so the trail is as
// bright as the original's.
double AlphaAt(const Particle& p, const Table& table) {
  const double life = double(table.life);
  const double fade = double(table.fade_ticks);
  const double most = std::max(double(p.most_alpha), 0.0);
  // The 30 fps trail's byte-ticks over a life.
  double ticks = 0.0;
  Particle at = p;
  for (int32_t k = 0; k < table.life; k++) {
    at.age = float(k);
    ticks += double(ByteAt(at, table));
  }
  // The continuous alpha's integral over a life, per unit of `most`.
  const double f = std::min(fade, life);
  const double area = (life - f) + (fade > 0.0 ? f * f / (2.0 * fade) : 0.0);
  if (!(most > 0.0) || !(area > 0.0)) {
    return 0.0;
  }
  const double left = std::max(life - double(p.age), 0.0);
  const double shape = fade > 0.0 ? std::min(left / fade, 1.0) : (left > 0.0 ? 1.0 : 0.0);
  return shape * ticks / area;
}

// The byte drawn: AlphaAt scaled by the share of a tick the emit stands for
// so the overlapping quads add up to the 30 fps trail's opacity (the blend
// is alpha over, SrcAlpha / InvSrcAlpha: with the trail's alphas of a few
// 1/255 a linear sum is within half a percent of it), with a fixed dither
// per particle so the scaled-down byte keeps its mean.
int32_t DrawnByte(const Particle& p, const Table& table) {
  const double scaled = AlphaAt(p, table) * double(p.weight) + double(p.dither);
  return std::clamp(int32_t(std::floor(scaled)), 0, 255);
}

float Length3(const float v[3]) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

// --- --log_light_trails ---

struct Summary {
  std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
  uint32_t passes = 0, logic = 0, render = 0;
  double gap_sum = 0, gap_min = 1e9, gap_max = 0;
  int count_min = INT_MAX, count_max = 0;
  double w_min = 1e9, w_max = 0;
  double bytes_logic = 0, bytes_render = 0, expected = 0;
  uint32_t teleports = 0, clears = 0;
};
Summary g_summary;
uint32_t g_clears = 0;

void SummaryTick(bool game) {
  Summary& s = g_summary;
  const auto now = std::chrono::steady_clock::now();
  if (now - s.start < std::chrono::seconds(1) || s.passes == 0) {
    return;
  }
  if (game) {
    ITC_LOG_INFO("light trail summary (game): {} ticks, front gap min {:.3f} mean {:.3f} max "
                 "{:.3f} m, count {}..{}, bytes mean {:.1f}, declined {}",
                 s.passes, s.gap_min, s.gap_sum / s.passes, s.gap_max, s.count_min, s.count_max,
                 s.bytes_logic / s.passes, g_declined);
    g_declined = 0;
  } else {
    ITC_LOG_INFO("light trail summary: {} passes ({} logic, {} render-only), front gap min "
                 "{:.3f} mean {:.3f} max {:.3f} m, count {}..{}, sum_w {:.2f}..{:.2f}, bytes "
                 "mean logic {:.2f} render-only {:.2f} expected {:.2f}, teleports {}, clears {}",
                 s.passes, s.logic, s.render, s.gap_min, s.gap_sum / s.passes, s.gap_max,
                 s.count_min, s.count_max, s.w_min, s.w_max,
                 s.logic ? s.bytes_logic / s.logic : 0.0,
                 s.render ? s.bytes_render / s.render : 0.0, s.expected / s.passes,
                 s.teleports, g_clears);
  }
  s = Summary{};
  s.start = now;
}

void LogTrail(const Trail& t, const Table& table, const float now[3], double share) {
  const bool render_only = frame_pacing::GameMessages_IsRenderOnlyPass();
  float gap = -1.0f;
  if (t.count > 0) {
    const Particle& newest = At(t, t.count - 1);
    const float d[3] = {newest.pos[0] - newest.jitter[0] - now[0], newest.pos[1] - now[1],
                        newest.pos[2] - newest.jitter[1] - now[2]};
    gap = Length3(d);
  }
  double sum_w = 0, expected = 0;
  int32_t bytes = 0;
  for (int n = 0; n < t.count; n++) {
    const Particle& p = At(t, n);
    sum_w += p.weight;
    expected += AlphaAt(p, table) * p.weight;
    bytes += DrawnByte(p, table);
  }
  const float oldest_age = t.count > 0 ? At(t, 0).age : 0.0f;
  ITC_LOG_INFO("light trail: pass {} {} light {} share {:.3f} n {} count {} "
               "front_gap {:.3f} m oldest_age {:.2f} sum_w {:.2f} sum_bytes {} exp_bytes {:.2f} "
               "s {:.3f} m_tick {:.3f} teleports {}",
               frame_pacing::GameMessages_PassNumber(), render_only ? "render-only" : "logic",
               4 + t.light, share, t.last_n, t.count, gap, oldest_age, sum_w,
               bytes, expected, t.last_speed, Length3(t.moved_tick), t.teleports);
  Summary& s = g_summary;
  s.passes++;
  (render_only ? s.render : s.logic)++;
  (render_only ? s.bytes_render : s.bytes_logic) += bytes;
  s.expected += expected;
  if (gap >= 0.0f) {
    s.gap_sum += gap;
    s.gap_min = std::min<double>(s.gap_min, gap);
    s.gap_max = std::max<double>(s.gap_max, gap);
  }
  s.count_min = std::min(s.count_min, t.count);
  s.count_max = std::max(s.count_max, t.count);
  s.w_min = std::min(s.w_min, sum_w);
  s.w_max = std::max(s.w_max, sum_w);
  s.teleports = t.teleports;
  SummaryTick(false);
}

void Push(Trail& t, const Particle& p) {
  t.ring.push_back(p);
  t.count = int(t.ring.size());
}

void Step(Trail& t, uint32_t effect, uint32_t overlays, uint32_t scratch, double share) {
  const bool emitting = t.emit_mark == g_logic_serial && t.light >= 0;
  const bool aging = t.age_mark == g_logic_serial;
  if (!emitting && !aging) {
    return;  // the game's gates left the trail alone this tick: it holds
  }
  Table table;
  if (!ReadTable(effect, &table)) {
    return;
  }
  float now[3] = {};
  const bool ok = emitting && LampPointNow(overlays, 4 + t.light, scratch, now);
  if (emitting && !ok) {
    t.have_prev = false;
  }
  // Emptied this tick (ParticlesB::Reset). Some car overlays find their
  // model again on every tick (CarOverlays::Update's matrix check fails:
  // their body matrix is another car's or none) and reset their children,
  // so their trail, at the followed car's lights, is a one-tick stub: at 30
  // fps one particle at the light at full weight. It's kept that way: one
  // emit at a tick's weight, then moved with the light on every pass, so
  // the stub doesn't grow and vanish each tick (a 30 Hz pulse).
  const bool stub = t.cleared_mark == g_logic_serial;
  if (stub && ok && t.count > 0 && t.have_prev) {
    for (int n = 0; n < t.count; n++) {
      for (int k = 0; k < 3; k++) {
        At(t, n).pos[k] += now[k] - t.lamp_prev[k];
      }
    }
    std::copy(std::begin(now), std::end(now), t.lamp_prev);
    t.last_n = 0;
    return;
  }
  // The light's motion this pass, as a tick's (ParticlesB::Update's speed
  // depends on it nonlinearly, so it's taken per tick, then scaled by the
  // share). With no emit the last is kept, as the game keeps its +2800.
  if (ok) {
    float moved[3] = {};
    if (t.have_prev) {
      for (int k = 0; k < 3; k++) {
        moved[k] = float(double(now[k] - t.lamp_prev[k]) / share);
      }
      if (!(Length3(moved) <= kTeleportPerTick)) {
        t.teleports++;
        Restart(t, effect);
        std::fill(std::begin(moved), std::end(moved), 0.0f);
      }
    }
    std::copy(std::begin(moved), std::end(moved), t.moved_tick);
  }
  // ParticlesB::Update's speed: the table's size times the motion's length
  // plus 0.70, at most 0.95; every particle moves by the motion times it.
  float speed = float(base::Fma(double(table.size), double(Length3(t.moved_tick)),
                                double(G::particles_b_least_speed())));
  speed = std::min(speed, G::particles_b_most_speed());
  t.last_speed = speed;
  if (aging && !stub) {
    // Aged by the share, the expired dropped before the emit (so none is
    // ever declined), then moved.
    for (int n = 0; n < t.count; n++) {
      At(t, n).age = float(double(At(t, n).age) + share);
    }
    // (Less a little: the summed shares of a tick round below 1.)
    while (t.count > 0 && At(t, 0).age >= float(table.life) - 1e-3f) {
      t.ring.pop_front();
      t.count--;
    }
    float by[3];
    for (int k = 0; k < 3; k++) {
      by[k] = float(double(t.moved_tick[k]) * double(speed) * share);
    }
    for (int n = 0; n < t.count; n++) {
      Particle& p = At(t, n);
      for (int k = 0; k < 3; k++) {
        p.pos[k] += by[k];
      }
    }
  }
  t.last_n = 0;
  if (ok) {
    {
      // One emit every pass at the light, standing for the pass's share of
      // a tick; below 30 fps (a share over 1, at most 2) one a tick's
      // share, the earlier placed where the light's line had them by now.
      const double w = stub ? 1.0 : share;
      const int n = std::max(1, int(std::ceil(w - 1e-3)));
      const double half = G::half();
      const float most_alpha = float(
          double(float(t.factor * double(G::particles_b_size_scale()))) * double(table.alpha));
      for (int j = 0; j < n; j++) {
        const double age = w * double(n - 1 - j) / double(n);
        Particle p{};
        // ParticlesB::Emit's draws in its order, from the trail's own seed.
        const double angle = RandomRangeFrom(t.seed, G::angle_low(), G::angle_high());
        const double distance = RandomRangeFrom(t.seed, G::spread_low(), G::spread_high());
        double x = float(double(float(std::cos(angle))) * distance);
        x = float(x * half);
        double z = float(double(float(std::sin(angle))) * distance);
        z = float(z * half);
        p.pick_a = uint8_t(int32_t(RandFrom(t.seed)) % 3);
        p.pick_b = uint8_t(int32_t(RandFrom(t.seed)) % 4);
        const double behind = (1.0 - double(speed)) * age;
        for (int k = 0; k < 3; k++) {
          p.pos[k] = float(double(now[k]) - double(t.moved_tick[k]) * behind);
        }
        p.pos[0] = float(double(p.pos[0]) + x);
        p.pos[2] = float(double(p.pos[2]) + z);
        p.jitter[0] = float(x);
        p.jitter[1] = float(z);
        p.age = float(age);
        p.weight = float(w / double(n));
        p.most_alpha = most_alpha;
        const double golden = 0.5 + double(t.serial++) * 0.6180339887498949;
        p.dither = float(golden - std::floor(golden));
        Push(t, p);
      }
      t.last_n = n;
    }
    std::copy(std::begin(now), std::end(now), t.lamp_prev);
    t.have_prev = true;
  }
  if (ITC_FLAG(log_light_trails) && !g_logged && ok) {
    g_logged = true;
    LogTrail(t, table, now, share);
  }
}

}  // namespace

void BeginLogicPass() {
  g_logic_serial++;
}

void BeginPassLog() {
  g_logged = false;
  g_record_logged = false;
}

void NoteEmit(uint32_t effect, uint32_t overlays, int32_t light, double factor) {
  Trail& t = TrailFor(effect);
  t.overlays = overlays;
  t.light = light;
  t.factor = factor;
  t.emit_mark = g_logic_serial;
}

bool NoteAge(uint32_t effect) {
  const auto it = g_trails.find(effect);
  if (it == g_trails.end()) {
    return false;
  }
  it->second->age_mark = g_logic_serial;
  return true;
}

void NoteDeclined() {
  g_declined++;
}

void StepOverlay(uint32_t overlays, uint32_t scratch, double share) {
  if (!(share > 0.0) || g_trails.empty()) {
    return;
  }
  const uint8_t* effects = schema::CarOverlays(overlays).particles_b();
  for (uint32_t i = 0; i < 4; i++) {
    uint32_t effect;
    std::memcpy(&effect, effects + 4 * i, 4);
    effect = __builtin_bswap32(effect);
    if (effect == 0) {
      continue;
    }
    const auto it = g_trails.find(effect);
    if (it == g_trails.end() || it->second->overlays != overlays) {
      continue;
    }
    Step(*it->second, effect, overlays, scratch, share);
  }
}

bool Record(uint64_t r1, uint64_t r13, uint32_t effect, uint32_t pass, uint64_t r6,
            uint64_t r7, uint64_t r8, double* f1_inout, uint64_t* r3_out) {
  const auto it = g_trails.find(effect);
  if (it == g_trails.end()) {
    if (ITC_FLAG(log_light_trails) && !g_record_logged) {
      g_record_logged = true;
      ITC_LOG_INFO("light trail record: pass {}: effect {:08X} has no ring of its own, the "
                   "game's drawn ({} trails known)",
                   frame_pacing::GameMessages_PassNumber(), effect, g_trails.size());
    }
    return false;
  }
  Trail& t = *it->second;
  Table table;
  const bool have_table = ReadTable(effect, &table);
  // ParticlesB::Record's 68,416-byte frame and its sprite list at +176.
  const uint32_t sp = uint32_t(r1) - 68416;
  guest::StoreU32(sp, uint32_t(r1));
  const uint32_t list = sp + 176;
  const uint32_t holder = schema::ParticlesB(effect).texture_holder();
  const uint32_t texture = holder != 0 ? guest::LoadU32(holder) : 0;
  // The list emptied for the next lists' worth of quads.
  auto start_list = [&] {
    lifted::ScalarFloatMode();
    sprites::ResetSprites(list, sprites::kListCorners);
    guest::StoreU32(list + 0x109F4, texture);
    guest::StoreU32(list + 68, 1);
  };
  start_list();
  // The camera pass, its direction at +464: the quads' axes face it
  // (right = dir x (0, 1, 0), up = right x dir), sized per particle.
  const uint32_t camera = 0x826BAC00u + 592u * pass;
  const float dir[3] = {guest::LoadFloat(camera + 464), guest::LoadFloat(camera + 468),
                        guest::LoadFloat(camera + 472)};
  if (Length3(dir) != 0.0f) {
    const float r[3] = {-dir[2], 0.0f, dir[0]};
    const float u[3] = {r[1] * dir[2] - r[2] * dir[1], r[2] * dir[0] - r[0] * dir[2],
                        r[0] * dir[1] - r[1] * dir[0]};
    const float lr = Length3(r), lu = Length3(u);
    if (lr > 0.0f && lu > 0.0f && std::isfinite(lr) && std::isfinite(lu)) {
      for (int k = 0; k < 3; k++) {
        t.axis_r[k] = r[k] / lr;
        t.axis_u[k] = u[k] / lu;
      }
    }
  }
  const uint32_t layer = sprites::LayerFor(pass);
  uint32_t quads = 0;
  lifted::Result o{0, *f1_inout};
  // The list drawn as it stands (a trail longer than a list's room is drawn
  // in several, oldest first).
  // Each quad's alpha (0-1) unrounded: drawn with kProgramTrail, whose
  // vertex keeps 16 bits of it (a byte rounded most of a trail's faint
  // particles to 0 or 1, and they flickered on and off).
  static std::vector<float> alphas;
  alphas.clear();
  auto draw_list = [&] {
    guest::StoreU32(list + 0x109F0, quads);
    sprites::SetTrailAlphas(alphas.data());
    o = sprites::DrawSpriteList(sp, r13, list, camera, layer, r6, r7, r8, 0, o.f1);
    sprites::SetTrailAlphas(nullptr);
    alphas.clear();
  };
  bool drew = false;
  uint32_t total_quads = 0, lists = 0;
  if (have_table) {
    const float half = 0.5f;
    for (int n = 0; n < t.count; n++) {
      const Particle& p = At(t, n);
      const double exact = AlphaAt(p, table) * double(p.weight) / 255.0;
      if (!(exact > 0.0)) {
        continue;
      }
      const int32_t alpha = DrawnByte(p, table);
      if (quads == kListQuads) {
        lists++;
        draw_list();
        drew = true;
        quads = 0;
        start_list();
      }
      const float size = float(double(table.size) +
                               std::min(double(p.age), double(table.life)) /
                                   double(2 * table.life));
      float hr[3], hu[3], up[3];
      for (int k = 0; k < 3; k++) {
        up[k] = t.axis_u[k] * size;
        hr[k] = t.axis_r[k] * size * half;
        hu[k] = up[k] * half;
      }
      float c[4][3];
      for (int k = 0; k < 3; k++) {
        c[0][k] = (p.pos[k] - hr[k]) - hu[k];
        c[1][k] = (p.pos[k] + hr[k]) - hu[k];
        c[2][k] = c[0][k] + up[k];
        c[3][k] = c[1][k] + up[k];
      }
      const uint32_t corners = list + 80 + 64 * quads;
      const uint32_t colors = list + 32080 + 64 * quads;
      for (uint32_t corner = 0; corner < 4; corner++) {
        for (uint32_t k = 0; k < 3; k++) {
          guest::StoreFloat(corners + 16 * corner + 4 * k, c[corner][k]);
        }
        guest::StoreFloat(corners + 16 * corner + 12, 1.0f);
        guest::StoreU32(colors + 16 * corner + 0, 200);
        guest::StoreU32(colors + 16 * corner + 4, 200);
        guest::StoreU32(colors + 16 * corner + 8, 200);
        guest::StoreU32(colors + 16 * corner + 12, uint32_t(alpha));
      }
      guest::StoreU32(list + 64080 + 4 * quads, p.pick_b);
      guest::StoreU32(list + 66080 + 4 * quads, p.pick_a);
      alphas.push_back(float(exact));
      quads++;
      total_quads++;
    }
  }
  if (quads > 0 || !drew) {
    lists++;
    draw_list();
  }
  if (ITC_FLAG(log_light_trails) && !g_record_logged) {
    g_record_logged = true;
    ITC_LOG_INFO("light trail record: pass {} {} light {} camera pass {}: {} particles, {} "
                 "quads drawn in {} lists",
                 frame_pacing::GameMessages_PassNumber(),
                 frame_pacing::GameMessages_IsRenderOnlyPass() ? "render-only" : "logic",
                 4 + t.light, pass, t.count, total_quads, lists);
  }
  *r3_out = o.r3;
  *f1_inout = o.f1;
  return true;
}

void Clear(uint32_t effect) {
  const auto it = g_trails.find(effect);
  if (it != g_trails.end()) {
    if (ITC_FLAG(log_light_trails)) {
      ITC_LOG_INFO("light trail clear: pass {} {} effect {:08X} overlays {:08X} light {}: {} "
                   "particles dropped",
                   frame_pacing::GameMessages_PassNumber(),
                   frame_pacing::GameMessages_IsRenderOnlyPass() ? "render-only" : "logic",
                   effect, it->second->overlays, 4 + it->second->light, it->second->count);
    }
    Restart(*it->second, effect);
    it->second->cleared_mark = g_logic_serial;
    g_clears++;
  }
}

void Erase(uint32_t effect) {
  g_trails.erase(effect);
}

void ClearAll() {
  for (auto& [effect, trail] : g_trails) {
    Restart(*trail, effect);
  }
  if (!g_trails.empty()) {
    g_clears++;
  }
}

void LogGameTrail(uint32_t overlays, uint32_t scratch) {
  if (g_logged) {
    return;
  }
  const uint8_t* effects = schema::CarOverlays(overlays).particles_b();
  for (uint32_t i = 0; i < 4; i++) {
    uint32_t effect;
    std::memcpy(&effect, effects + 4 * i, 4);
    effect = __builtin_bswap32(effect);
    if (effect == 0) {
      continue;
    }
    const schema::ParticlesB b(effect);
    const int32_t capacity = int32_t(b.capacity());
    const int32_t count = int32_t(b.count());
    const int32_t oldest = int32_t(b.oldest());
    constexpr int32_t kMostEntries =
        int32_t((schema::ParticlesB::kSize - 128) / schema::ParticlesBEntry::kSize);
    if (capacity <= 0 || capacity > kMostEntries || count <= 0 || count > capacity ||
        oldest < 0 || oldest >= capacity) {
      continue;
    }
    float lamp[3];
    if (!LampPointNow(overlays, int32_t(4 + i), scratch, lamp)) {
      continue;
    }
    auto entry_at = [&](int32_t n) {
      return schema::ParticlesBEntry(b.entries_address() +
                                     uint32_t((oldest + n) % capacity) *
                                         schema::ParticlesBEntry::kSize);
    };
    int32_t bytes = 0;
    for (int32_t n = 0; n < count; n++) {
      bytes += int32_t(entry_at(n).alpha_int());
    }
    const uint32_t at =
        schema::OverlayParticle(entry_at(count - 1).particle_address()).position_address();
    const float d[3] = {guest::LoadFloat(at) - lamp[0], guest::LoadFloat(at + 4) - lamp[1],
                        guest::LoadFloat(at + 8) - lamp[2]};
    const float gap = Length3(d);
    g_logged = true;
    ITC_LOG_INFO("light trail (game): pass {} light {} count {}/{} front_gap {:.3f} m "
                 "sum_bytes {} declined {}",
                 frame_pacing::GameMessages_PassNumber(), 4 + i, count, capacity, gap, bytes,
                 g_declined);
    Summary& s = g_summary;
    s.passes++;
    s.bytes_logic += bytes;
    s.gap_sum += gap;
    s.gap_min = std::min<double>(s.gap_min, gap);
    s.gap_max = std::max<double>(s.gap_max, gap);
    s.count_min = std::min(s.count_min, count);
    s.count_max = std::max(s.count_max, count);
    SummaryTick(true);
    return;
  }
}

}  // namespace race_overlays::light_trails
