// See stream_ahead.h.

#include "native/stream_ahead.h"

#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include "base/flags.h"
#include "base/log.h"
#include "debug/slow_frames.h"
#include "native/state.h"
#include "native/texture_layers.h"

ITC_FLAG_BOOL(throttle_streaming, false, "ITC",
              "Direct3D 9: spread what loads in a race over several frames: a piece of the course "
              "is drawn once its textures and meshes are on the GPU, a car's parts as each is "
              "made, and old textures are destroyed a few a frame");

namespace native::stream_ahead {

namespace {

constexpr uint32_t kMostUpdates = 20;  // of 30 a second
constexpr double kNear = 250.0;        // a piece's distance: missing, it would be seen
constexpr uint32_t kCarUpdates = 90;   // the course shown this long before cars are spread
constexpr size_t kCarBytes = 512 * 1024;  // a packet's

struct Piece {
  uint32_t xpr = 0;
  MeshCount meshes;
  uint32_t updates = 0;
};

std::atomic<bool> g_shown{false};
std::mutex g_mutex;
std::unordered_map<uint32_t, Piece> g_pieces;  // not drawn yet, by object
std::unordered_set<uint32_t> g_xprs;           // not sent yet
thread_local MeshCount t_meshes;
uint32_t g_updates_shown = 0;  // main thread
uint32_t g_car_packet = UINT32_MAX;
size_t g_car_bytes = 0;
uint32_t g_car_meshes = 0;

}  // namespace

void SetCourseShown(bool shown) {
  g_updates_shown = shown ? g_updates_shown + 1 : 0;
  if (g_shown.load(std::memory_order_relaxed) != shown) {
    g_shown.store(shown, std::memory_order_relaxed);
  }
}

bool Streaming() {
  return g_shown.load(std::memory_order_relaxed) && ITC_FLAG(throttle_streaming) &&
         !TextureLayers_Merging();
}

void BeginPiece() { t_meshes = std::make_shared<std::atomic<int32_t>>(0); }

void EndPiece(uint32_t object, uint32_t xpr_data) {
  std::lock_guard lock(g_mutex);
  g_pieces[object] = {xpr_data ? GpuPhysicalAddress(xpr_data) : 0, std::move(t_meshes), 0};
  t_meshes = nullptr;
}

MeshCount PieceMeshes() { return t_meshes; }

void PieceReset(uint32_t object) {
  std::lock_guard lock(g_mutex);
  g_pieces.erase(object);
}

bool PieceReady(uint32_t object, double distance) {
  std::lock_guard lock(g_mutex);
  auto it = g_pieces.find(object);
  if (it == g_pieces.end()) {
    return true;
  }
  Piece& p = it->second;
  if (Streaming()) {
    const int32_t meshes = p.meshes ? p.meshes->load(std::memory_order_acquire) : 0;
    const bool textures = p.xpr && g_xprs.contains(p.xpr);
    // Its meshes always (a draw group made without its mesh stays without).
    if (meshes > 0 || (textures && p.updates < kMostUpdates && distance > kNear)) {
      p.updates++;
      return false;
    }
    if (debug::SlowFrames_On()) {
      ITC_LOG_INFO("course piece {:08X} drawn {} updates after it loaded{}, {:.0f} away", object,
                   p.updates, textures ? " (its textures not all sent)" : "", distance);
    }
  }
  g_pieces.erase(it);
  return true;
}

bool TakeCarMesh(uint32_t packet) {
  if (g_car_packet != packet) {
    if (g_car_meshes >= 4 && debug::SlowFrames_On()) {
      ITC_LOG_INFO("car meshes made in a packet: {} ({:.2f} MB), the course shown for {} updates",
                   g_car_meshes, double(g_car_bytes) / 1048576.0, g_updates_shown);
    }
    g_car_packet = packet;
    g_car_bytes = 0;
    g_car_meshes = 0;
  }
  return g_car_bytes < kCarBytes || g_updates_shown < kCarUpdates || !Streaming();
}

void CarMeshMade(size_t bytes) {
  g_car_bytes += bytes;
  g_car_meshes++;
}

void XprPending(uint32_t data) {
  std::lock_guard lock(g_mutex);
  g_xprs.insert(data);
}

void XprDone(uint32_t data) {
  std::lock_guard lock(g_mutex);
  g_xprs.erase(data);
}

}  // namespace native::stream_ahead
