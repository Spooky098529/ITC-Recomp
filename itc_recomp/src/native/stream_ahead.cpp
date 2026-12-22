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

ITC_FLAG_BOOL(stream_ahead, true, "ITC",
              "Direct3D 9: draw a piece of the course that loads in a race once its textures and "
              "meshes are on the GPU, made over several frames, rather than all in the frame it's "
              "first drawn in");

namespace native::stream_ahead {

namespace {

constexpr uint32_t kMostUpdates = 20;  // of 30 a second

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

}  // namespace

void SetCourseShown(bool shown) {
  if (g_shown.load(std::memory_order_relaxed) != shown) {
    g_shown.store(shown, std::memory_order_relaxed);
  }
}

bool Streaming() {
  return g_shown.load(std::memory_order_relaxed) && ITC_FLAG(stream_ahead) &&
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
    if (meshes > 0 || (textures && p.updates < kMostUpdates)) {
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

void XprPending(uint32_t data) {
  std::lock_guard lock(g_mutex);
  g_xprs.insert(data);
}

void XprDone(uint32_t data) {
  std::lock_guard lock(g_mutex);
  g_xprs.erase(data);
}

}  // namespace native::stream_ahead
