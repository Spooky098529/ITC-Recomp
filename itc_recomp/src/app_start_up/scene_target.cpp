// The scene target's set-up natively (start_up.h,
// docs/functions/app-start-up.md): its surfaces and texture made with the
// graphics resources' plain C++ under the device lock.

#include "app_start_up/start_up.h"

#include "base/flags.h"
#include "base/log.h"
#include "graphics/resources.h"
#include "graphics/video_output.h"
#include "guest.h"
#include "memory/c_runtime_heap.h"
#include "schema/app_start_up.h"
#include "schema/scene_target.h"

namespace app_start_up {

namespace {

void Store(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}
// A surface's 12-byte parameters (the EDRAM base, the hi-z base, a word),
// in the original's frame.
void Parameters(uint32_t at, uint32_t edram) {
  Store(at + 0, edram);
  Store(at + 4, 0);
  Store(at + 8, 0);
}

ITC_FLAG_BOOL(hdr, true, "ITC",
              "The 3D view drawn in floating point (the game's own, values above white kept "
              "for the glow and motion blur); false: in 8-bit color, as the screen (lighter "
              "on the GPU, the glow a little dimmer around the brightest lights)");

// The 3D view's color: the 360's 7e3 float format (drawn as RGBA16F), or
// with --hdr=false 8-bit color (the game's own 8888 surfaces' format).
constexpr uint32_t kColorFormat = 0x1A2201BF;
constexpr uint32_t kColor8Format = 0x18280186;
constexpr uint32_t kDepthFormat = 0x1A220197;
constexpr uint32_t kTextureFormat = 0x182801B6;
constexpr uint32_t kSceneWidth = 1280, kSceneHeight = 720;

}  // namespace

void TilingLargestTile(uint32_t tiling, uint32_t out) {
  ITC_NATIVE_RUNNING("sub_8209ADD8 Tiling::LargestTile");
  const schema::Tiling block(tiling);
  const schema::TilingTileSize largest(out);
  largest.set_width(0);
  largest.set_height(0);
  const uint32_t count = block.tile_count();
  for (uint32_t i = 0; i < count; i++) {
    const schema::TilingTile tile(block.tiles_address() + 16 * i);
    const uint32_t width = tile.right() - tile.left();
    const uint32_t height = tile.bottom() - tile.top();
    if (width > largest.width()) {
      largest.set_width(width);
    }
    if (height > largest.height()) {
      largest.set_height(height);
    }
  }
}

uint32_t SceneTargetConstruct(uint32_t target, uint32_t frame,
                              const VideoOutputCall& video_output) {
  ITC_NATIVE_RUNNING("sub_8209B070 SceneTarget::SceneTarget");
  namespace vo = graphics::video_output;
  const schema::SceneTarget self(target);
  // The original's 1024 x 576 (the 360's 3D view, upscaled to the screen
  // after): the screen's 1280 x 720, so the view is drawn at the frame's
  // size and nothing is upscaled.
  self.set_width(kSceneWidth);
  self.set_mode(0);
  self.set_height(kSceneHeight);
  const uint32_t local = frame + 80;
  Store(local, vo::LockDevice(video_output(0)));
  const uint32_t width = self.width();
  const uint32_t height = self.height();
  Parameters(frame + 112, 0);
  Parameters(frame + 96, 0);
  self.set_color(graphics::CreateSurface(width, height, ITC_FLAG(hdr) ? kColorFormat : kColor8Format,
                                         1, frame + 112));
  Store(frame + 96, graphics::SurfaceEdramTiles(width, height, kTextureFormat, 1));
  Store(frame + 100, 0);
  self.set_depth(graphics::CreateSurface(width, height, kDepthFormat, 1, frame + 96));
  self.set_texture(graphics::CreateTexture(1280, 720, 1, 1, 0, kTextureFormat, 3));
  const auto tiling = schema::AppStartUpGlobals::display_tiling();
  const uint32_t type = tiling.multisample_type();
  Parameters(frame + 112, 0);
  Parameters(frame + 96, 0);
  TilingLargestTile(tiling.address, frame + 88);
  const schema::TilingTileSize largest(frame + 88);
  const uint32_t tile_width = largest.width();
  const uint32_t tile_height = largest.height();
  uint32_t w = 0;
  uint32_t h = 0;
  if (type == 0) {
    h = (tile_height + 15) & ~15u;
    w = (tile_width + 79) / 80 * 80;
  } else if (type == 1) {
    h = (tile_height + 7) & ~7u;
    w = (tile_width + 79) / 80 * 80;
  } else if (type == 2) {
    h = (tile_height + 7) & ~7u;
    w = (tile_width + 39) / 40 * 40;
  }
  h = (h + 31) & ~31u;
  w = (w + 31) & ~31u;
  const int32_t multisample = int32_t(type);
  self.set_tile_color(
      graphics::CreateSurface(w, h, kColorFormat, multisample, frame + 112));
  Store(frame + 96, graphics::SurfaceEdramTiles(w, h, kColorFormat, multisample));
  Store(frame + 100, 0);
  self.set_tile_depth(
      graphics::CreateSurface(w, h, kDepthFormat, multisample, frame + 96));
  vo::UnlockDevice(video_output(1), local);
  return target;
}

std::optional<uint32_t> SceneTargetCreate(uint32_t interface, uint32_t frame,
                                          const VideoOutputCall& video_output) {
  schema::AppStartUpGlobals::set_scene_target_app(interface);
  const auto block = memory::crt::OperatorNew(32);
  if (!block) {
    return std::nullopt;
  }
  ITC_NATIVE_RUNNING("sub_8209B378 SceneTarget::Create");
  const uint32_t target =
      *block != 0 ? SceneTargetConstruct(*block, frame, video_output) : 0;
  schema::AppStartUpGlobals::set_scene_target(target);
  return target;
}

}  // namespace app_start_up
