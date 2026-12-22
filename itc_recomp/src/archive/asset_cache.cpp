// The asset cache (asset_cache.h).

#include "archive/asset_cache.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <format>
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
#include "draws/cars/cached_meshes.h"
#include "game_data/game_data.h"
#include "helpers/executable.h"
#include "native/buffers.h"
#include "native/disk_cache.h"
#include "native/textures.h"

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

ITC_FLAG_BOOL(asset_cache, false, "ITC",
              "Load the archives' assets from cache/assets/ next to the executable when they're "
              "there (docs/asset-cache.md)");
ITC_FLAG_DECLARE(bool, give_back_xpr_data);

namespace archive {

namespace {

// Moves with anything that changes what the files hold.
constexpr uint32_t kVersion = 3;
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
// The cars' meshes (cached_meshes.h), each asset's together: BUILD's only (the
// course's models are merged as they load).
constexpr const char* kMeshes = "meshes.bin";
constexpr const char* kIndex = "index.bin";
constexpr const char* kPartial = "partial.bin";

constexpr uint64_t kMeshesAbout = 1900ull << 20;

// index.bin: the header, then `count` entries by id, in the PC's byte order.
struct IndexHeader {
  uint32_t magic = kMagic, version = kVersion;
  uint64_t archives[2] = {};    // ArchiveIdentity
  uint64_t data_bytes[2] = {};  // the data files' sizes
  uint64_t mesh_bytes = 0;      // meshes.bin's size
  uint32_t count = 0, unused = 0;
  uint64_t entries_hash = 0;
};
struct IndexEntry {
  uint64_t offset = 0;
  uint32_t bytes = 0;  // 0: not kept
  uint32_t hash = 0;   // of the bytes (AssetHash)
  // Its meshes in meshes.bin, the same way.
  uint64_t mesh_offset = 0;
  uint32_t mesh_bytes = 0, mesh_hash = 0;
};

// partial.bin, while the cache is being made: this header, then an IndexEntry
// for each asset gone through, by id, written after its bytes are. What a
// stopped build goes on from.
struct PartialHeader {
  uint32_t magic = 0x50435449;  // 'ITCP'
  uint32_t version = kVersion;
  uint64_t archives[2] = {};  // ArchiveIdentity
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

// The bytes free for us in a folder. Not std::filesystem::space on Windows: it
// brings in GetFinalPathNameByHandleW, which XP lacks.
std::optional<uint64_t> FreeSpace(const std::filesystem::path& folder) {
#ifdef _WIN32
  ULARGE_INTEGER bytes = {};
  if (!GetDiskFreeSpaceExW(folder.c_str(), &bytes, nullptr, nullptr)) {
    return std::nullopt;
  }
  return bytes.QuadPart;
#else
  std::error_code error;
  const std::filesystem::space_info space = std::filesystem::space(folder, error);
  return error ? std::nullopt : std::optional<uint64_t>(space.available);
#endif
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
  // An asset's bytes once unpacked.
  uint32_t bytes(uint32_t i) const {
    return Big32(entry(i) + 8) ? Big32(entry(i) + 8) : Big32(entry(i) + 4);
  }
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
  File meshes;
  std::vector<IndexEntry> entries;  // by id
  XXH3_state_t reading;             // the asset being read's hash so far
};
Cache g_cache;

// An asset's meshes into memory, unless they are. Without them the game's
// thread converts its own (PartMeshFor).
void ReadMeshes(uint32_t id) {
  const IndexEntry& e = g_cache.entries[id];
  if (e.mesh_bytes == 0 || draws::cars::cached::Loaded(id)) {
    return;
  }
  std::vector<uint8_t> bytes(e.mesh_bytes);
  if (!ReadFrom(g_cache.meshes.get(), e.mesh_offset, bytes.data(), bytes.size()) ||
      AssetHash(bytes.data(), bytes.size()) != e.mesh_hash) {
    ITC_LOG_ERROR("asset cache: can't read asset {}'s meshes", id);
    return;
  }
  draws::cars::cached::Add(id, std::move(bytes));
}

// Its textures are only read by the native XPR::Create and the texture
// cache's XPR uploads.
bool Usable() {
  return native::Buffers_NativeMemcpy() && ITC_FLAG(give_back_xpr_data);
}

}  // namespace

bool AssetCache_Open() {
  g_cache = {};
  if (!ITC_FLAG(asset_cache)) {
    return false;
  }
  if (!Usable()) {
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
  std::error_code error;
  if (std::filesystem::file_size(folder / kMeshes, error) != header.mesh_bytes || error ||
      !(cache.meshes = OpenAt(folder / kMeshes, "rb"))) {
    ITC_LOG_WARN("asset cache: {} isn't whole; not used", kMeshes);
    return false;
  }
  cache.entries.resize(header.count);
  std::memcpy(cache.entries.data(), index->data() + sizeof(header), entry_bytes);
  g_cache = std::move(cache);
  ITC_LOG_INFO("asset cache: in use ({} assets, {:.0f} MB)",
               std::count_if(g_cache.entries.begin(), g_cache.entries.end(),
                             [](const IndexEntry& e) { return e.bytes != 0; }),
               double(header.data_bytes[0] + header.data_bytes[1] + header.mesh_bytes) / 1048576.0);
  return true;
}

bool AssetCache_On() { return ITC_FLAG(asset_cache); }

bool AssetCache_Missing() {
  return ITC_FLAG(asset_cache) && Usable() && !AssetCache_Open() && FindArchive(kArchives[0]) &&
         FindArchive(kArchives[1]);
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
  if (offset + bytes < size) {
    return true;
  }
  if (uint32_t(XXH3_64bits_digest(&g_cache.reading)) != g_cache.entries[id].hash) {
    return false;
  }
  ReadMeshes(id);
  return true;
}

// --- Making it ---

namespace {

struct BuildCounts {
  std::atomic<uint32_t> kept{0}, unpack_failed{0};
  std::atomic<uint32_t> xprs{0}, xprs_left{0}, textures{0}, shapes{0};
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

// partial.bin being written: the entries wait until their assets' bytes are
// out.
struct Journal {
  File file;
  std::vector<IndexEntry> waiting;
  uint64_t waiting_bytes = 0;

  bool Flush(std::FILE* data, std::FILE* meshes) {
    const bool ok = std::fflush(data) == 0 && (!meshes || std::fflush(meshes) == 0) &&
                    std::fwrite(waiting.data(), sizeof(IndexEntry), waiting.size(), file.get()) ==
                        waiting.size() &&
                    std::fflush(file.get()) == 0;
    waiting.clear();
    waiting_bytes = 0;
    return ok;
  }
};

const char* const kCantWrite = "The cache's files can't be written. Is the disk full?";
const char* const kCantRead = "The game's archives can't be read.";

// The assets of one archive from `first` on gone through by several threads,
// written to its data file in order from `written` on. False when stopped, or
// with progress.error set. With `meshes_path`, its part files' meshes go there,
// from `meshes_written` on.
bool BuildArchive(const SourceArchive& source, const std::filesystem::path& path,
                  const std::filesystem::path* meshes_path, uint32_t first, IndexEntry* entries,
                  uint64_t& written, uint64_t& meshes_written, Journal& journal, BuildCounts& counts,
                  AssetCacheProgress& progress) {
  File out = OpenAt(path, "ab"), meshes_out;
  if (meshes_path) {
    meshes_out = OpenAt(*meshes_path, "ab");
  }
  if (!out || (meshes_path && !meshes_out)) {
    progress.error = kCantWrite;
    return false;
  }
  std::atomic<uint32_t> next{first};
  std::atomic<bool> failed{false};
  std::mutex mutex;  // turn, written, the files, progress.error
  std::condition_variable turn_changed;
  uint32_t turn = first;  // the asset whose turn to be written it is
  bool stopped = false;   // no asset is written after one left out
  auto worker = [&] {
    File in = OpenAt(source.dat, "rb");
    std::vector<uint8_t> packed, asset, meshes;
    for (uint32_t i; (i = next.fetch_add(1)) < source.count();) {
      const uint8_t* e = source.entry(i);
      const uint32_t stored = Big32(e + 4), unpacked = Big32(e + 8);
      bool keep = false, read_failed = false;
      const bool gone_through = !failed && !progress.stop;
      if (gone_through && stored != 0) {
        const uint64_t offset = uint64_t(Big32(e)) * kSector;
        std::vector<uint8_t>& read = unpacked ? packed : asset;
        read.resize(stored);
        if (!in || !ReadFrom(in.get(), offset, read.data(), read.size())) {
          ITC_LOG_ERROR("asset cache: can't read asset {} of {}", i, source.dat.string());
          read_failed = true;
        } else if (unpacked) {
          asset.resize(unpacked);
          keep = UclUnpackHost(packed.data(), packed.size(), asset.data(), asset.size());
          if (keep) {
            ConvertXprs(asset, counts);
          } else {
            counts.unpack_failed++;  // left to the game's own way
          }
        } else {
          // Stored as it is: only worth keeping for its textures and meshes.
          keep = ConvertXprs(asset, counts);
        }
      }
      meshes.clear();
      if (meshes_path && gone_through && stored != 0 && !read_failed && (keep || !unpacked)) {
        uint32_t shapes = 0;
        meshes = draws::cars::cached::ConvertPartFiles(asset, shapes);
        counts.shapes += shapes;
        keep = keep || !meshes.empty();
      }
      const uint32_t hash = keep ? AssetHash(asset.data(), asset.size()) : 0;
      const uint32_t mesh_hash = meshes.empty() ? 0 : AssetHash(meshes.data(), meshes.size());
      std::unique_lock lock(mutex);
      turn_changed.wait(lock, [&] { return turn == i; });
      stopped = stopped || !gone_through;
      if (read_failed && !failed) {
        progress.error = kCantRead;
        failed = true;
      }
      if (!stopped && !failed) {
        if (keep) {
          entries[i] = {written, uint32_t(asset.size()), hash};
          written += asset.size();
          if (!meshes.empty()) {
            entries[i].mesh_offset = meshes_written;
            entries[i].mesh_bytes = uint32_t(meshes.size());
            entries[i].mesh_hash = mesh_hash;
            meshes_written += meshes.size();
          }
          counts.kept++;
        }
        journal.waiting.push_back(entries[i]);
        journal.waiting_bytes += uint64_t(entries[i].bytes) + entries[i].mesh_bytes;
        if ((keep && std::fwrite(asset.data(), 1, asset.size(), out.get()) != asset.size()) ||
            (!meshes.empty() &&
             std::fwrite(meshes.data(), 1, meshes.size(), meshes_out.get()) != meshes.size()) ||
            (journal.waiting_bytes >= (32u << 20) &&
             !journal.Flush(out.get(), meshes_out.get()))) {
          progress.error = kCantWrite;
          failed = true;
        }
        progress.done += source.bytes(i);
      }
      turn++;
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
  if (!failed && !journal.Flush(out.get(), meshes_out.get())) {
    progress.error = kCantWrite;
    failed = true;
  }
  return !failed && !stopped;
}

// What a stopped build left: the entries of the assets it went through, and
// the bytes of each data file they take (the files cut to that). Empty when
// there's nothing to go on from.
std::vector<IndexEntry> ReadPartial(const std::filesystem::path& folder,
                                    const PartialHeader& expected, uint32_t first_count,
                                    uint32_t count, uint64_t (&bytes)[2],
                                    uint64_t& mesh_bytes) {
  const auto partial = ReadAll(folder / kPartial);
  if (!partial || partial->size() < sizeof(PartialHeader) ||
      std::memcmp(partial->data(), &expected, sizeof(PartialHeader)) != 0) {
    return {};
  }
  std::vector<IndexEntry> entries((partial->size() - sizeof(PartialHeader)) / sizeof(IndexEntry));
  if (entries.empty() || entries.size() > count) {
    return {};
  }
  std::memcpy(entries.data(), partial->data() + sizeof(PartialHeader),
              entries.size() * sizeof(IndexEntry));
  uint64_t ends[3] = {};  // the last meshes.bin's
  for (size_t i = 0; i < entries.size(); i++) {
    if (entries[i].bytes) {
      uint64_t& end = ends[i >= first_count];
      if (entries[i].offset != end) {
        return {};
      }
      end += entries[i].bytes;
    }
    if (entries[i].mesh_bytes) {
      if (entries[i].mesh_offset != ends[2]) {
        return {};
      }
      ends[2] += entries[i].mesh_bytes;
    }
  }
  for (size_t i = 0; i < 3; i++) {
    const std::filesystem::path path = folder / (i < 2 ? kArchives[i].cache : kMeshes);
    std::error_code error;
    const uint64_t size = std::filesystem::file_size(path, error);
    if (error ? ends[i] != 0 : size < ends[i]) {
      return {};
    }
    if (!error && size > ends[i]) {
      std::filesystem::resize_file(path, ends[i], error);
      if (error) {
        return {};
      }
    }
    (i < 2 ? bytes[i] : mesh_bytes) = ends[i];
  }
  return entries;
}

}  // namespace

bool AssetCache_Build(AssetCacheProgress& progress) {
  const auto start = std::chrono::steady_clock::now();
  const std::filesystem::path folder = Folder();
  auto remove = [&](const char* name) {
    std::error_code ignored;
    std::filesystem::remove(folder / name, ignored);
  };
  auto remove_all = [&] {
    remove(kIndex);
    remove(kPartial);
    remove(kMeshes);
    for (const ArchiveNames& names : kArchives) {
      remove(names.cache);
    }
  };
  auto fail = [&](std::string why) {
    ITC_LOG_ERROR("asset cache: not made: {}", why);
    progress.error = std::move(why);
    return false;
  };
  std::array<std::optional<SourceArchive>, 2> sources;
  IndexHeader header;
  PartialHeader partial;
  for (size_t i = 0; i < kArchives.size(); i++) {
    sources[i] = FindArchive(kArchives[i]);
    if (!sources[i]) {
      return fail(kCantRead);
    }
    header.archives[i] = partial.archives[i] = sources[i]->identity;
  }
  const uint32_t first_count = sources[0]->count(), count = first_count + sources[1]->count();
  if (first_count != kFirstCrsId) {
    return fail("The game's archives aren't the ones expected.");
  }
  std::error_code error;
  std::filesystem::create_directories(folder, error);
  if (folder.empty() || error) {
    return fail("The cache's folder can't be made.");
  }
  // A cache without its index isn't used: it comes last.
  remove(kIndex);
  std::vector<IndexEntry> entries = ReadPartial(folder, partial, first_count, count,
                                                header.data_bytes, header.mesh_bytes);
  const uint32_t resumed = uint32_t(entries.size());
  entries.resize(count);
  Journal journal;
  if (resumed) {
    ITC_LOG_INFO("asset cache: going on from asset {} of {}", resumed, count);
    // Written anew, so it ends with a whole entry.
  } else {
    remove_all();
  }
  journal.file = OpenAt(folder / kPartial, "wb");
  if (!journal.file || std::fwrite(&partial, sizeof(partial), 1, journal.file.get()) != 1 ||
      std::fwrite(entries.data(), sizeof(IndexEntry), resumed, journal.file.get()) != resumed ||
      std::fflush(journal.file.get()) != 0) {
    journal.file.reset();
    remove_all();
    return fail(kCantWrite);
  }
  uint64_t total = 0, done = 0;
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t bytes =
        i < first_count ? sources[0]->bytes(i) : sources[1]->bytes(i - first_count);
    total += bytes;
    done += i < resumed ? bytes : 0;
  }
  progress.total = total;
  progress.done = done;
  const std::optional<uint64_t> available = FreeSpace(folder);
  // The meshes' size isn't known before they're made: about this much.
  const uint64_t needed =
      total - done + (kMeshesAbout - std::min(kMeshesAbout, header.mesh_bytes));
  if (available && *available < needed) {
    return fail(std::format("There isn't enough disk space: it needs {:.1f} GB, and {:.1f} GB is "
                            "free.",
                            double(needed) / 1073741824.0,
                            double(*available) / 1073741824.0));
  }
  BuildCounts counts;
  for (uint32_t i = 0; i < kArchives.size(); i++) {
    const uint32_t base = i ? first_count : 0;
    const uint32_t first = std::min(resumed > base ? resumed - base : 0, sources[i]->count());
    const std::filesystem::path meshes = folder / kMeshes;
    if (!BuildArchive(*sources[i], folder / kArchives[i].cache, i == 0 ? &meshes : nullptr, first,
                      entries.data() + base, header.data_bytes[i], header.mesh_bytes, journal,
                      counts, progress)) {
      journal.file.reset();
      if (progress.error.empty()) {
        ITC_LOG_INFO("asset cache: stopped; the next build goes on from there");
        return false;
      }
      remove_all();
      return fail(progress.error);
    }
  }
  header.count = count;
  header.entries_hash = base::Hash64(entries.data(), entries.size() * sizeof(IndexEntry));
  File index = OpenAt(folder / kIndex, "wb");
  if (!index || std::fwrite(&header, sizeof(header), 1, index.get()) != 1 ||
      std::fwrite(entries.data(), sizeof(IndexEntry), entries.size(), index.get()) !=
          entries.size() ||
      std::fflush(index.get()) != 0) {
    index.reset();
    journal.file.reset();
    remove_all();
    return fail(kCantWrite);
  }
  journal.file.reset();
  remove(kPartial);
  ITC_LOG_INFO("asset cache: made in {:.1f} s: {} assets, {:.0f} and {:.0f} MB; {} XPR files with "
               "{} textures converted, {} left as they were; {} car shapes converted, {:.0f} MB; {} "
               "assets not unpacked",
               std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(),
               counts.kept.load(), header.data_bytes[0] / 1048576.0,
               header.data_bytes[1] / 1048576.0, counts.xprs.load(), counts.textures.load(),
               counts.xprs_left.load(), counts.shapes.load(), header.mesh_bytes / 1048576.0,
               counts.unpack_failed.load());
  return true;
}

}  // namespace archive
