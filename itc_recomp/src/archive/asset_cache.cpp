// The asset cache (asset_cache.h).

#include "archive/asset_cache.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "archive/archive.h"
#include "base/flags.h"
#include "base/hash.h"
#include "base/log.h"
#include "game_data/game_data.h"
#include "helpers/executable.h"
#include "native/buffers.h"
#include "native/disk_cache.h"
#include "native/textures.h"

ITC_FLAG_BOOL(asset_cache, false, "ITC",
              "Load the archives' assets from cache/assets/ next to the executable when they're "
              "there (docs/asset-cache.md)");
ITC_FLAG_DECLARE(bool, give_back_xpr_data);

namespace archive {

namespace {

// Moves with anything that changes what the files hold.
constexpr uint32_t kVersion = 1;
constexpr uint32_t kMagic = 0x41435449;  // 'ITCA'
constexpr uint32_t kSector = 2048;

// The archives, each with a data file of its own: both stay under FAT32's
// 4 GB.
struct ArchiveNames {
  const char* toc;
  const char* dat;
  const char* cache;
};
constexpr std::array<ArchiveNames, 2> kArchives = {{
    {"DATA\\BUILD\\TXR\\BUILD.TOC", "DATA\\BUILD\\TXR\\BUILD.DAT", "build.bin"},
    {"DATA\\BUILD\\TXR\\BUILD_CRS.TOC", "DATA\\BUILD\\TXR\\BUILD_CRS.DAT", "build_crs.bin"},
}};
constexpr const char* kIndex = "index.bin";

// index.bin: the header, then `count` entries by id, in the PC's byte order.
struct IndexHeader {
  uint32_t magic = kMagic, version = kVersion;
  uint64_t archives[2] = {};    // ArchiveIdentity
  uint64_t data_bytes[2] = {};  // the data files' sizes
  uint32_t count = 0, unused = 0;
  uint64_t entries_hash = 0;
};
struct IndexEntry {
  uint64_t offset = 0;
  uint32_t bytes = 0;  // 0: not kept
  uint32_t hash = 0;   // of the bytes (AssetHash)
};

uint32_t AssetHash(const uint8_t* data, size_t bytes) {
  return uint32_t(base::Hash64(data, bytes));
}

uint32_t Big32(const uint8_t* p) {
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}

struct FileCloser {
  void operator()(std::FILE* f) const { std::fclose(f); }
};
using File = std::unique_ptr<std::FILE, FileCloser>;

File OpenAt(const std::filesystem::path& path, const char* mode) {
  File file(native::OpenFile(path, mode));
  if (file && mode[0] == 'r') {
    // Whole assets are read: stdio's buffer would only be thrown away.
    std::setvbuf(file.get(), nullptr, _IONBF, 0);
  }
  return file;
}

bool ReadFrom(std::FILE* file, uint64_t offset, uint8_t* out, size_t bytes) {
#ifdef _WIN32
  const bool there = _fseeki64(file, int64_t(offset), SEEK_SET) == 0;
#else
  const bool there = fseeko(file, off_t(offset), SEEK_SET) == 0;
#endif
  return there && std::fread(out, 1, bytes, file) == bytes;
}

std::filesystem::path Folder() {
  std::error_code error;
  const std::filesystem::path exe = helpers::ExecutableFolder(error);
  return error ? std::filesystem::path() : exe / "cache" / "assets";
}

std::optional<std::vector<uint8_t>> ReadAll(const std::filesystem::path& path) {
  std::error_code error;
  const uint64_t size = std::filesystem::file_size(path, error);
  if (error || size > (64u << 20)) {
    return std::nullopt;
  }
  File file = OpenAt(path, "rb");
  std::vector<uint8_t> data(size);
  if (!file || !ReadFrom(file.get(), 0, data.data(), data.size())) {
    return std::nullopt;
  }
  return data;
}

// An archive's table of contents and what tells it from another release's:
// the table's bytes and the data file's size.
struct SourceArchive {
  std::vector<uint8_t> toc;
  std::filesystem::path dat;
  uint64_t identity = 0;
  uint32_t count() const { return uint32_t(toc.size() / 16 - 1); }
  const uint8_t* entry(uint32_t i) const { return toc.data() + 16 * (size_t(i) + 1); }
};

std::optional<SourceArchive> FindArchive(const ArchiveNames& names) {
  const auto toc = game_data::Find(names.toc);
  const auto dat = game_data::Find(names.dat);
  if (!toc || !dat) {
    return std::nullopt;
  }
  auto bytes = ReadAll(*toc);
  std::error_code error;
  const uint64_t size = std::filesystem::file_size(*dat, error);
  if (!bytes || bytes->size() < 32 || error) {
    return std::nullopt;
  }
  SourceArchive a;
  a.identity = base::Hash64(bytes->data(), bytes->size(), size);
  a.toc = std::move(*bytes);
  a.dat = *dat;
  return a;
}

struct Cache {
  std::array<File, 2> files;
  std::vector<IndexEntry> entries;  // by id
  XXH3_state_t reading;             // the asset being read's hash so far
};
Cache g_cache;

}  // namespace

bool AssetCache_Open() {
  g_cache = {};
  if (!ITC_FLAG(asset_cache)) {
    return false;
  }
  // Its textures are only read by the native XPR::Create and the texture
  // cache's XPR uploads.
  if (!native::Buffers_NativeMemcpy() || !ITC_FLAG(give_back_xpr_data)) {
    ITC_LOG_WARN("asset cache: not used without --native_memcpy and --give_back_xpr_data");
    return false;
  }
  const std::filesystem::path folder = Folder();
  const auto index = ReadAll(folder / kIndex);
  if (!index) {
    ITC_LOG_INFO("asset cache: none made yet");
    return false;
  }
  IndexHeader header;
  if (index->size() < sizeof(header)) {
    ITC_LOG_WARN("asset cache: its index is cut short; not used");
    return false;
  }
  std::memcpy(&header, index->data(), sizeof(header));
  const size_t entry_bytes = index->size() - sizeof(header);
  if (header.magic != kMagic || header.version != kVersion ||
      entry_bytes != size_t(header.count) * sizeof(IndexEntry) ||
      base::Hash64(index->data() + sizeof(header), entry_bytes) != header.entries_hash) {
    ITC_LOG_WARN("asset cache: made by another version, or damaged; not used");
    return false;
  }
  Cache cache;
  for (size_t i = 0; i < kArchives.size(); i++) {
    const auto source = FindArchive(kArchives[i]);
    if (!source || source->identity != header.archives[i]) {
      ITC_LOG_WARN("asset cache: made from other game files; not used");
      return false;
    }
    std::error_code error;
    const std::filesystem::path path = folder / kArchives[i].cache;
    if (std::filesystem::file_size(path, error) != header.data_bytes[i] || error) {
      ITC_LOG_WARN("asset cache: {} isn't whole; not used", kArchives[i].cache);
      return false;
    }
    cache.files[i] = OpenAt(path, "rb");
    if (!cache.files[i]) {
      ITC_LOG_WARN("asset cache: can't open {}; not used", kArchives[i].cache);
      return false;
    }
  }
  cache.entries.resize(header.count);
  std::memcpy(cache.entries.data(), index->data() + sizeof(header), entry_bytes);
  g_cache = std::move(cache);
  ITC_LOG_INFO("asset cache: in use ({} assets, {:.0f} MB)",
               std::count_if(g_cache.entries.begin(), g_cache.entries.end(),
                             [](const IndexEntry& e) { return e.bytes != 0; }),
               double(header.data_bytes[0] + header.data_bytes[1]) / 1048576.0);
  return true;
}

uint32_t AssetCache_Size(uint32_t id) {
  return id < g_cache.entries.size() ? g_cache.entries[id].bytes : 0;
}

bool AssetCache_Read(uint32_t id, uint32_t offset, uint8_t* out, uint32_t bytes) {
  const uint32_t size = AssetCache_Size(id);
  if (offset > size || bytes > size - offset) {
    return false;
  }
  if (!ReadFrom(g_cache.files[id >= kFirstCrsId].get(), g_cache.entries[id].offset + offset, out,
                bytes)) {
    return false;
  }
  if (offset == 0) {
    XXH3_64bits_reset(&g_cache.reading);
  }
  XXH3_64bits_update(&g_cache.reading, out, bytes);
  return offset + bytes < size ||
         uint32_t(XXH3_64bits_digest(&g_cache.reading)) == g_cache.entries[id].hash;
}

// --- Making it ---

namespace {

struct BuildCounts {
  std::atomic<uint32_t> kept{0}, unpack_failed{0};
  std::atomic<uint32_t> xprs{0}, xprs_left{0}, textures{0};
};

// The XPR files in an asset (whole, or in its containers at any depth), found
// by their magic word and sizes, their textures converted.
bool ConvertXprs(std::vector<uint8_t>& asset, BuildCounts& counts) {
  bool any = false;
  for (size_t at = 0; at + 12 <= asset.size();) {
    if (Big32(&asset[at]) == native::kXpr2Magic) {
      const uint64_t bytes = 12ull + Big32(&asset[at + 4]) + Big32(&asset[at + 8]);
      if (bytes <= asset.size() - at) {
        if (const uint32_t textures = native::ConvertXprFile(&asset[at], size_t(bytes))) {
          counts.xprs++;
          counts.textures += textures;
          any = true;
        } else {
          counts.xprs_left++;  // as it is: converted as it's loaded
        }
        at += size_t((bytes + 3) & ~3ull);
        continue;
      }
    }
    at += 4;
  }
  return any;
}

// The assets of one archive gone through by several threads, written to its
// data file in order.
bool BuildArchive(const SourceArchive& source, const std::filesystem::path& path,
                  IndexEntry* entries, uint64_t& data_bytes, BuildCounts& counts,
                  AssetCacheProgress& progress) {
  File out = OpenAt(path, "wb");
  if (!out) {
    ITC_LOG_ERROR("asset cache: can't write {}", path.string());
    return false;
  }
  std::atomic<uint32_t> next{0};
  std::atomic<bool> failed{false};
  std::mutex mutex;
  std::condition_variable turn_changed;
  uint32_t turn = 0;  // the asset whose turn to be written it is
  uint64_t written = 0;
  auto worker = [&] {
    File in = OpenAt(source.dat, "rb");
    std::vector<uint8_t> packed, asset;
    for (uint32_t i; (i = next.fetch_add(1)) < source.count();) {
      const uint8_t* e = source.entry(i);
      const uint32_t stored = Big32(e + 4), unpacked = Big32(e + 8);
      bool keep = false;
      if (!failed && !progress.stop && stored != 0) {
        const uint64_t offset = uint64_t(Big32(e)) * kSector;
        std::vector<uint8_t>& read = unpacked ? packed : asset;
        read.resize(stored);
        if (!in || !ReadFrom(in.get(), offset, read.data(), read.size())) {
          ITC_LOG_ERROR("asset cache: can't read asset {} of {}", i, source.dat.string());
          failed = true;
        } else if (unpacked) {
          asset.resize(unpacked);
          keep = UclUnpackHost(packed.data(), packed.size(), asset.data(), asset.size());
          if (keep) {
            ConvertXprs(asset, counts);
          } else {
            counts.unpack_failed++;  // left to the game's own way
          }
        } else {
          // Stored as it is: only worth keeping for its textures.
          keep = ConvertXprs(asset, counts);
        }
      }
      const uint32_t hash = keep ? AssetHash(asset.data(), asset.size()) : 0;
      std::unique_lock lock(mutex);
      turn_changed.wait(lock, [&] { return turn == i; });
      if (keep && !failed && !progress.stop) {
        if (std::fwrite(asset.data(), 1, asset.size(), out.get()) == asset.size()) {
          entries[i] = {written, uint32_t(asset.size()), hash};
          written += asset.size();
          counts.kept++;
        } else {
          ITC_LOG_ERROR("asset cache: can't write {} (is the disk full?)", path.string());
          failed = true;
        }
      }
      turn++;
      progress.done++;
      lock.unlock();
      turn_changed.notify_all();
    }
  };
  // Each thread holds an asset (up to 110 MB, few over 10): fewer where
  // addresses are short.
  const uint32_t most = sizeof(void*) == 4 ? 2 : 8;
  std::vector<std::thread> threads(std::clamp(std::thread::hardware_concurrency(), 1u, most));
  for (std::thread& t : threads) {
    t = std::thread(worker);
  }
  for (std::thread& t : threads) {
    t.join();
  }
  data_bytes = written;
  if (std::fflush(out.get()) != 0 && !failed) {
    ITC_LOG_ERROR("asset cache: can't write {} (is the disk full?)", path.string());
    failed = true;
  }
  return !failed && !progress.stop;
}

}  // namespace

bool AssetCache_Build(AssetCacheProgress& progress) {
  const auto start = std::chrono::steady_clock::now();
  std::array<std::optional<SourceArchive>, 2> sources;
  uint64_t needed = 0;
  for (size_t i = 0; i < kArchives.size(); i++) {
    sources[i] = FindArchive(kArchives[i]);
    if (!sources[i]) {
      ITC_LOG_ERROR("asset cache: can't read {}", kArchives[i].toc);
      return false;
    }
    progress.total += sources[i]->count();
    for (uint32_t e = 0; e < sources[i]->count(); e++) {
      const uint8_t* entry = sources[i]->entry(e);
      needed += Big32(entry + 8) ? Big32(entry + 8) : Big32(entry + 4);
    }
  }
  if (sources[0]->count() != kFirstCrsId) {
    ITC_LOG_ERROR("asset cache: BUILD.TOC has {} assets, not {}", sources[0]->count(), kFirstCrsId);
    return false;
  }
  const std::filesystem::path folder = Folder();
  std::error_code error;
  std::filesystem::create_directories(folder, error);
  if (folder.empty() || error) {
    ITC_LOG_ERROR("asset cache: can't make {} ({})", folder.string(), error.message());
    return false;
  }
  // The index goes first and comes back last: a cache without one isn't used.
  auto remove_all = [&] {
    std::error_code ignored;
    std::filesystem::remove(folder / kIndex, ignored);
    for (const ArchiveNames& names : kArchives) {
      std::filesystem::remove(folder / names.cache, ignored);
    }
  };
  remove_all();
  const std::filesystem::space_info space = std::filesystem::space(folder, error);
  if (!error && space.available < needed) {
    ITC_LOG_ERROR("asset cache: needs up to {:.1f} GB in {}, {:.1f} GB free", needed / 1073741824.0,
                  folder.string(), space.available / 1073741824.0);
    return false;
  }
  IndexHeader header;
  std::vector<IndexEntry> entries(sources[0]->count() + sources[1]->count());
  BuildCounts counts;
  for (size_t i = 0; i < kArchives.size(); i++) {
    header.archives[i] = sources[i]->identity;
    if (!BuildArchive(*sources[i], folder / kArchives[i].cache,
                      entries.data() + (i ? sources[0]->count() : 0), header.data_bytes[i], counts,
                      progress)) {
      ITC_LOG_WARN("asset cache: not made{}", progress.stop ? " (stopped)" : "");
      remove_all();
      return false;
    }
  }
  header.count = uint32_t(entries.size());
  header.entries_hash = base::Hash64(entries.data(), entries.size() * sizeof(IndexEntry));
  File index = OpenAt(folder / kIndex, "wb");
  if (!index || std::fwrite(&header, sizeof(header), 1, index.get()) != 1 ||
      std::fwrite(entries.data(), sizeof(IndexEntry), entries.size(), index.get()) !=
          entries.size() ||
      std::fflush(index.get()) != 0) {
    ITC_LOG_ERROR("asset cache: can't write its index");
    index.reset();
    remove_all();
    return false;
  }
  ITC_LOG_INFO("asset cache: made in {:.1f} s: {} assets, {:.0f} and {:.0f} MB; {} XPR files with "
               "{} textures converted, {} left as they were; {} assets not unpacked",
               std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(),
               counts.kept.load(), header.data_bytes[0] / 1048576.0,
               header.data_bytes[1] / 1048576.0, counts.xprs.load(), counts.textures.load(),
               counts.xprs_left.load(), counts.unpack_failed.load());
  return true;
}

}  // namespace archive
