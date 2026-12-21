// The asset cache (docs/asset-cache.md): the archives' assets as the loader
// would leave them, made ahead of time and kept in cache/assets/ next to the
// executable: unpacked, their XPR files' textures untiled and in the PC's
// byte order (native::ConvertXprFile), the rest as the archives have it. The
// loader thread reads an asset from here in place of its archive's read and
// Ucl::Unpack (src/hooks/archive_streaming.cpp); one that isn't here comes
// from the archive as before.

#pragma once

#include <atomic>
#include <cstdint>

namespace archive {

// Opens the cache (--asset_cache) if there's one made from these archives by
// this version; whether it's used. Once, before the loader thread starts.
bool AssetCache_Open();

// The bytes kept for an asset, 0 for one that isn't in the cache.
uint32_t AssetCache_Size(uint32_t id);

// `bytes` bytes of an asset from `offset` in it into `out`: the whole asset,
// in order, in one call or several. False when they can't be read, or (the
// last call) when the asset isn't what was written. One thread at a time.
bool AssetCache_Read(uint32_t id, uint32_t offset, uint8_t* out, uint32_t bytes);

// Makes the cache from the archives under the game data root (on several
// threads), in place of any there. `progress` counts the assets gone through
// of `total`, for another thread to show; `stop` set ends it. False when it
// failed or was stopped (logged): nothing is left behind.
struct AssetCacheProgress {
  std::atomic<uint32_t> done{0}, total{0};
  std::atomic<bool> stop{false};
};
bool AssetCache_Build(AssetCacheProgress& progress);

}  // namespace archive
