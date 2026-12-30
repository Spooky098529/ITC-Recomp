#include "mods/loader.h"

#include <algorithm>
#include <charconv>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include "archive/archive.h"
#include "base/flags.h"
#include "base/log.h"
#include "game_data/game_data.h"
#include "guest.h"
#include "memory/handles.h"
#include "memory/heap.h"
#include "mods/api_functions.h"
#include "mods/mod_names.h"
#include "mods/mod_table.h"
#include "mods/mod_xml.h"
#include "mods/overlay.h"
#include "mods/pictures.h"
#include "schema/archive.h"

ITC_FLAG_BOOL(enable_mods, false, "ITC",
              "Load the mods the mods setting lists (docs/logic-mods.md, docs/data-mods.md)");
ITC_FLAG_STRING(mods, "", "ITC",
                "The mods to load, in order: their folders' names in the mods folder, separated by commas");

namespace mods {
namespace {

// The library at `path`, else null and why.
void* Open(const std::filesystem::path& path, std::string* error) {
#ifdef _WIN32
  // Its own folder searched for what it needs; no message boxes.
  const UINT mode = SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
  HMODULE library = LoadLibraryExW(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
  const DWORD code = GetLastError();
  SetErrorMode(mode);
  if (!library) {
    *error = code == ERROR_BAD_EXE_FORMAT
                 ? "it's built for another kind of Windows program (64-bit or 32-bit)"
                 : "Windows error " + std::to_string(code);
  }
  return library;
#else
  void* library = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!library) {
    const char* text = dlerror();
    *error = text ? text : "dlopen failed";
  }
  return library;
#endif
}

void* Symbol(void* library, const char* name) {
#ifdef _WIN32
  return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(library), name));
#else
  return dlsym(library, name);
#endif
}

void Close(void* library) {
#ifdef _WIN32
  FreeLibrary(static_cast<HMODULE>(library));
#else
  dlclose(library);
#endif
}

// A mod's code: the library at `path`. `options_file`: where its options are kept.
bool LoadCode(const std::filesystem::path& path, const std::string& name,
              const std::filesystem::path& options_file) {
  // The mods' apis, kept for good: the mods keep pointers to them.
  static std::vector<std::unique_ptr<Mod>> loaded;
  std::string error;
  void* library = Open(path, &error);
  if (!library) {
    ITC_LOG_ERROR("mods: {} not loaded: {}", name, error);
    return false;
  }
  const auto version = reinterpret_cast<uint32_t (*)()>(Symbol(library, "itc_mod_api_version"));
  const auto init = reinterpret_cast<int (*)(const ItcModApi*)>(Symbol(library, "itc_mod_init"));
  if (!version || !init) {
    ITC_LOG_ERROR("mods: {} not loaded: not a mod (no ITC_MOD_INIT)", name);
    Close(library);
    return false;
  }
  if (const uint32_t built_for = version();
      built_for < kOldestApiVersion || built_for > ITC_MOD_API_VERSION) {
    ITC_LOG_ERROR("mods: {} not loaded: built for mod API version {}, {} (this has {}, and takes {} on)",
                  name, built_for,
                  built_for > ITC_MOD_API_VERSION ? "it needs a newer version of the game"
                                                  : "too old: it needs an update from its author",
                  ITC_MOD_API_VERSION, kOldestApiVersion);
    Close(library);
    return false;
  }
  auto mod = std::make_unique<Mod>(Mod{ApiFunctions(), name, options_file, {}});
  const Table before = g_table;
  g_hooks_open = true;
  const bool started = init(&mod->api) != 0;
  g_hooks_open = false;
  if (!started) {
    g_table = before;
    ITC_LOG_ERROR("mods: {} not loaded: it refused to start", name);
    Close(library);
    return false;
  }
  ITC_LOG_INFO("mods: loaded {}", name);
  overlay::AddMod(mod.get());
  loaded.push_back(std::move(mod));
  return true;
}

// --- File mods: a folder with a MOD.xml, its files served in place of the archives'.
// The same steps as SBX PC's overlay: each mod's folders scanned, the last mod's file for
// an id kept, the archives' index changed to it, and its path given as a loose file's. ---

constexpr uint32_t kBuildCount = archive::kFirstCrsId;  // BUILD's ids are below it
constexpr uint32_t kCrsCount = 1359;                    // BUILD_CRS's follow
// The game builds the paths it opens in buffers of 260.
constexpr size_t kLongestPath = 240;

struct ArchiveFile {
  uint32_t id = 0, size = 0;
  std::string path;  // "mods\\<mod>\\...", as the game's file class takes it
};

// One name of the mods setting: a folder with a MOD.xml.
struct Entry {
  std::string name;
  Manifest manifest;
  std::vector<ArchiveFile> files;
  std::map<uint32_t, std::vector<Picture>> pictures;  // by the id of the file they go in
  std::vector<std::string> errors;  // why it doesn't load
};

// The mods' table: what's served for an id. A whole file, single textures to put into the
// file (the mod's, else the game's own), or both. Filled by Load, read-only after ApplyFiles.
struct Served {
  ArchiveFile file;  // no path: the game's own
  std::string mod;
  std::vector<Picture> pictures;
  uint32_t made_size = 0;  // with the textures put in
  uint32_t guest_path = 0;
  // The game's own, as the index has it.
  uint32_t start_sector = 0, stored_size = 0, unpacked_size = 0;
};
std::map<uint32_t, Served> g_served;

bool g_any_loaded = false;  // set once, by Load

// The archive id a file's name gives (what's before the first dot). In a BUILD_CRS folder,
// also its number in that archive.
std::optional<uint32_t> ParseId(const std::string& name, bool crs) {
  const std::string text = name.substr(0, name.find('.'));
  uint32_t id = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), id);
  if (text.empty() || error != std::errc() || end != text.data() + text.size()) {
    return std::nullopt;
  }
  if (!crs) {
    return id < kBuildCount ? std::optional(id) : std::nullopt;
  }
  if (id < kCrsCount) {
    return kBuildCount + id;
  }
  return id >= kBuildCount && id < kBuildCount + kCrsCount ? std::optional(id) : std::nullopt;
}

// BUILD.xml and the ones it names (<Toc Path>, from its own folder), each once.
void AddTocs(const std::filesystem::path& toc, const std::string& mod,
             std::vector<std::filesystem::path>* tocs) {
  if (std::find(tocs->begin(), tocs->end(), toc) != tocs->end()) {
    return;
  }
  tocs->push_back(toc);
  std::string text;
  xml::ReadFile(toc, &text);
  for (const xml::Element& element : xml::Elements(text, "Toc")) {
    const std::string path = xml::Attribute(element.head, "Path");
    if (const auto next = FileIn(toc.parent_path(), path); !next.empty()) {
      AddTocs(next, mod, tocs);
    } else {
      ITC_LOG_WARN("mods: {}: {} names {}, which isn't there", mod, ToUtf8(toc.filename()), path);
    }
  }
}

// A BUILD.xml's single textures: <ById>'s <Xpr Id> (a file, by its number; `Pack` 0, as
// each has one texture pack) with a <Bitmap Index File> each. The first for a texture counts.
void ReadPictures(Entry& mod, const std::string& text, const std::filesystem::path& folder,
                  const std::string& toc) {
  size_t missing = 0;
  const auto number = [](const std::string& value) -> std::optional<uint32_t> {
    uint32_t n = 0;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), n);
    return !value.empty() && error == std::errc() && end == value.data() + value.size()
               ? std::optional(n)
               : std::nullopt;
  };
  for (const xml::Element& section : xml::Elements(text, "ById")) {
    for (const xml::Element& xpr : xml::Elements(section.body, "Xpr")) {
      const std::string id_text = xml::Attribute(xpr.head, "Id");
      const std::string pack = xml::Attribute(xpr.head, "Pack");
      const auto id = number(id_text);
      if (!id || *id >= kBuildCount + kCrsCount || (!pack.empty() && number(pack) != 0u)) {
        ITC_LOG_WARN("mods: {}: {}'s textures for file {} (Pack {}) left out: there's no such file "
                     "or pack",
                     mod.name, toc, id_text, pack);
        continue;
      }
      std::vector<Picture>& pictures = mod.pictures[*id];
      for (const xml::Element& line : xml::Elements(xpr.body, "Bitmap")) {
        const std::string index_text = xml::Attribute(line.head, "Index");
        const auto index = number(index_text);
        const std::string name = xml::Attribute(line.head, "File");
        Picture picture;
        picture.file = FileIn(folder, name);
        if (picture.file.empty()) {
          missing++;  // (a list can name textures not made yet)
          continue;
        }
        picture.shown = mod.name + "'s " + name;
        std::string problem;
        if (!index) {
          problem = "its Index (" + index_text + ") isn't a number";
        } else if (std::any_of(pictures.begin(), pictures.end(),
                               [&](const Picture& p) { return p.index == *index; })) {
          problem = "another of its lines is for the same texture";
        } else {
          picture.index = *index;
          ReadPictureHeader(&picture, &problem);
        }
        if (!problem.empty()) {
          ITC_LOG_WARN("mods: {} (file {}, texture {}) left out: {}", picture.shown, *id,
                       index_text, problem);
          continue;
        }
        pictures.push_back(std::move(picture));
      }
      if (pictures.empty()) {
        mod.pictures.erase(*id);
      }
    }
  }
  if (missing) {
    ITC_LOG_WARN("mods: {}: {} names {} textures that aren't there", mod.name, toc, missing);
  }
}

// The files of a mod's <Build> or <BuildCrs> folder: the ones its BUILD.xml or
// BUILD_CRS.xml lists, then those named by id. The first for an id counts.
void ScanArchiveFolder(Entry& mod, const std::filesystem::path& root, const std::string& folder,
                       bool crs) {
  if (folder.empty()) {
    return;
  }
  const std::filesystem::path dir = Resolve(root, folder);
  std::error_code error;
  if (dir.empty() || !std::filesystem::is_directory(dir, error)) {
    mod.errors.push_back("it has no folder " + folder);
    return;
  }
  const auto shown = [&](const std::filesystem::path& file) {
    std::string path = ToUtf8(file.lexically_relative(root));
    std::replace(path.begin(), path.end(), '\\', '/');
    return path;
  };
  const auto add = [&](uint32_t id, const std::filesystem::path& file) {
    std::string path = std::string(kFolder) + "\\" + mod.name + "\\" + shown(file);
    std::replace(path.begin(), path.end(), '/', '\\');
    std::error_code size_error;
    const uint64_t size = std::filesystem::file_size(file, size_error);
    const char* problem = nullptr;
    if (std::any_of(path.begin(), path.end(), [](char c) { return c < 0x20 || c > 0x7E; })) {
      problem = "its path isn't plain ASCII";
    } else if (path.size() > kLongestPath) {
      problem = "its path is too long";
    } else if (size_error || size == 0 || size > 0x7FFFFFFF) {
      problem = "it's empty, too large or can't be read";
    } else if (std::any_of(mod.files.begin(), mod.files.end(),
                           [&](const ArchiveFile& other) { return other.id == id; })) {
      problem = "another of its files has the same number";
    }
    if (problem) {
      ITC_LOG_WARN("mods: {}: {} left out: {}", mod.name, shown(file), problem);
      return;
    }
    mod.files.push_back({id, uint32_t(size), std::move(path)});
  };

  std::vector<std::filesystem::path> tocs;
  if (const auto toc = FileIn(dir, crs ? "BUILD_CRS.xml" : "BUILD.xml"); !toc.empty()) {
    AddTocs(toc, mod.name, &tocs);
  }
  std::set<std::filesystem::path> listed;
  for (const std::filesystem::path& toc : tocs) {
    std::string text;
    xml::ReadFile(toc, &text);
    if (!xml::Elements(text, "ByHash").empty()) {
      ITC_LOG_WARN("mods: {}: {} has <ByHash> lines, which this version doesn't load", mod.name,
                   shown(toc));
    }
    ReadPictures(mod, text, toc.parent_path(), shown(toc));
    for (const xml::Element& element : xml::Elements(text, "File")) {
      const std::string id_text = xml::Attribute(element.head, "Id");
      const std::string path = xml::Attribute(element.head, "Path");
      const auto id = ParseId(id_text, crs);
      // The file itself, else the one it's a copy of (from the folder's root).
      auto file = FileIn(toc.parent_path(), path);
      if (file.empty()) {
        file = FileIn(dir, xml::Attribute(element.head, "Same"));
      }
      if (!id || file.empty()) {
        ITC_LOG_WARN("mods: {}: {}'s file {} (Id {}) left out: {}", mod.name, shown(toc), path,
                     id_text, id ? "it isn't there" : "not one of the archive's numbers");
        continue;
      }
      listed.insert(file);
      add(*id, file);
    }
  }

  std::vector<std::filesystem::path> files;
  for (std::filesystem::recursive_directory_iterator it(dir, error), end; !error && it != end;
       it.increment(error)) {
    std::error_code ignored;
    if (ToUtf8(it->path().filename()).starts_with('.')) {
      it.disable_recursion_pending();
    } else if (it->is_regular_file(ignored)) {
      files.push_back(it->path());
    }
  }
  std::sort(files.begin(), files.end());
  for (const std::filesystem::path& file : files) {
    const std::string extension = Upper(ToUtf8(file.extension()));
    if (listed.contains(file) || extension == ".XML" || extension == ".DDS" ||
        extension == ".TSV") {
      continue;
    }
    if (const auto id = ParseId(ToUtf8(file.filename()), crs)) {
      add(*id, file);
    } else {
      ITC_LOG_WARN("mods: {}: {} left out: not named by a number of the archive, nor in {}",
                   mod.name, shown(file), crs ? "BUILD_CRS.xml" : "BUILD.xml");
    }
  }
}

// What the mods folder has for a name of the setting.
Entry ReadEntry(const std::filesystem::path& folder, const std::string& name) {
  Entry mod;
  mod.name = mod.manifest.id = name;
  const std::filesystem::path root = folder / FromUtf8(name);
  const auto file = IsName(name) ? FileIn(root, kManifestFile) : std::filesystem::path();
  if (file.empty()) {
    mod.errors.push_back(std::string("there's no ") + kFolder + "/" + name + "/" + kManifestFile);
    return mod;
  }
  std::string text;
  if (!xml::ReadFile(file, &text)) {
    mod.errors.push_back("its MOD.xml can't be read");
    return mod;
  }
  mod.manifest = ParseManifest(text, &mod.errors);
  if (!mod.manifest.unsupported.empty()) {
    ITC_LOG_WARN("mods: {}: this version doesn't load its {}", name,
                 List(mod.manifest.unsupported));
  }
  if (mod.manifest.UnknownGame()) {
    ITC_LOG_WARN("mods: {}: its MOD.xml doesn't say which game it's for (Game=\"itc\"): if it was "
                 "made for Shutokou Battle X, it may replace the wrong files", name);
  }
  ScanArchiveFolder(mod, root, mod.manifest.build, false);
  ScanArchiveFolder(mod, root, mod.manifest.build_crs, true);
  if (!mod.manifest.library.empty() && FileIn(root, mod.manifest.library).empty()) {
    mod.errors.push_back("its code, " + mod.manifest.library + ", isn't there");
  }
  return mod;
}

// Which load, and their order: the setting's, but each after the ones it Requires or
// loads After.
std::vector<size_t> LoadOrder(std::vector<Entry>& mods) {
  const auto find = [&](const std::string& id) {
    return size_t(std::find_if(mods.begin(), mods.end(),
                               [&](const Entry& mod) { return mod.manifest.id == id; }) -
                  mods.begin());
  };
  const auto loads = [&](size_t i) { return i < mods.size() && mods[i].errors.empty(); };
  for (size_t i = 0; i < mods.size(); i++) {
    if (const size_t first = find(mods[i].manifest.id); loads(i) && first < i) {
      mods[i].errors.push_back("it has the same Id as " + mods[first].name);
    }
  }
  std::vector<size_t> order;
  for (bool changed = true; changed;) {
    changed = false;
    for (size_t i = 0; i < mods.size(); i++) {
      for (const std::string& id : mods[i].manifest.needs) {
        if (loads(i) && !loads(find(id))) {
          mods[i].errors.push_back("it needs " + id + ", which isn't enabled or doesn't load");
          changed = true;
        }
      }
      for (const std::string& id : mods[i].manifest.conflicts) {
        if (loads(i) && loads(find(id))) {
          mods[i].errors.push_back("it can't be used with " + id);
          changed = true;
        }
      }
    }
    if (changed) {
      continue;
    }
    // The earliest in the setting whose turn it can be, each time.
    order.clear();
    std::vector<bool> placed(mods.size());
    for (bool found = true; found;) {
      found = false;
      for (size_t i = 0; i < mods.size() && !found; i++) {
        const auto waits = [&](const std::string& id) {
          const size_t other = find(id);
          return loads(other) && !placed[other];
        };
        const Manifest& m = mods[i].manifest;
        if (loads(i) && !placed[i] && std::none_of(m.needs.begin(), m.needs.end(), waits) &&
            std::none_of(m.after.begin(), m.after.end(), waits)) {
          placed[i] = found = true;
          order.push_back(i);
        }
      }
    }
    for (size_t i = 0; i < mods.size(); i++) {
      if (loads(i) && !placed[i]) {
        mods[i].errors.push_back("its Requires and After go around in a circle");
        changed = true;
      }
    }
  }
  return order;
}

// A folder's code, if it has any, then its files over the earlier mods'.
bool LoadFolder(const std::filesystem::path& folder, Entry& mod) {
  const std::filesystem::path root = folder / FromUtf8(mod.name);
  if (mod.manifest.code && !LoadCode(FileIn(root, mod.manifest.library), mod.name,
                                     folder / FromUtf8(mod.name + ".toml"))) {
    return false;
  }
  for (ArchiveFile& file : mod.files) {
    Served& served = g_served[file.id];
    if (!served.mod.empty()) {
      ITC_LOG_INFO("mods: file {}: {}'s is used, not {}'s", file.id, mod.name, served.mod);
    }
    served.file = std::move(file);
    served.mod = mod.name;
  }
  size_t pictures = 0;
  for (auto& [id, list] : mod.pictures) {
    std::vector<Picture>& served = g_served[id].pictures;
    for (Picture& picture : list) {
      pictures++;
      const auto same = std::find_if(served.begin(), served.end(), [&](const Picture& other) {
        return other.index == picture.index;
      });
      if (same == served.end()) {
        served.push_back(std::move(picture));
        continue;
      }
      ITC_LOG_INFO("mods: file {} texture {}: {} is used, not {}", id, picture.index,
                   picture.shown, same->shown);
      *same = std::move(picture);
    }
  }
  ITC_LOG_INFO("mods: {}: {} files, {} textures", mod.name, mod.files.size(), pictures);
  return true;
}

// The path given for a file with single textures: made when it's opened (MakeFile).
constexpr std::string_view kMadePrefix = "mods\\file ";

// A whole file as it's served before textures are put in: the mod's, else the game's own,
// unpacked.
std::optional<std::vector<uint8_t>> ReadServed(uint32_t id, const Served& served) {
  const auto read = [](uint32_t handle, uint64_t offset, uint32_t size) {
    std::vector<uint8_t> bytes(size);
    if (game_data::ReadAt(handle, offset, bytes.data(), size) != size) {
      bytes.clear();
    }
    return bytes;
  };
  std::vector<uint8_t> bytes;
  if (!served.file.path.empty()) {
    const auto handle = game_data::Open(served.file.path);
    if (!handle) {
      return std::nullopt;
    }
    bytes = read(*handle, 0, served.file.size);
    game_data::Close(*handle);
  } else {
    const uint32_t archive = guest::LoadU32(
        schema::ArchiveGlobals::archive_handles_address() + (id < archive::kFirstCrsId ? 0 : 4));
    bytes = read(archive, uint64_t(served.start_sector) << 11, served.stored_size);
    if (served.unpacked_size && !bytes.empty()) {
      std::vector<uint8_t> unpacked(served.unpacked_size);
      if (!archive::UclUnpackHost(bytes.data(), bytes.size(), unpacked.data(), unpacked.size())) {
        return std::nullopt;
      }
      bytes = std::move(unpacked);
    }
  }
  return bytes.empty() ? std::nullopt : std::optional(std::move(bytes));
}

// The file a path of kMadePrefix names, with its textures put in (game_data::SetMakeFile).
std::optional<std::vector<uint8_t>> MakeFile(std::string_view path) {
  if (!path.starts_with(kMadePrefix)) {
    return std::nullopt;
  }
  uint32_t id = 0;
  std::from_chars(path.data() + kMadePrefix.size(), path.data() + path.size(), id);
  const auto found = g_served.find(id);
  if (found == g_served.end()) {
    return std::nullopt;
  }
  auto bytes = ReadServed(id, found->second);
  if (!bytes) {
    ITC_LOG_ERROR("mods: file {} can't be read to put textures in", id);
    return std::nullopt;
  }
  PutPictures(id, found->second.pictures, &*bytes);
  // The size the index gives, whatever was left out.
  bytes->resize(found->second.made_size);
  return bytes;
}

}  // namespace

void ApplyFiles() {
  using G = schema::ArchiveGlobals;
  const auto index_entry = [](uint32_t id) {
    const uint32_t index = id < archive::kFirstCrsId ? id : id - archive::kFirstCrsId;
    return schema::ArchiveTocEntry(archive::Toc(id) + ((index + 1) << 4));
  };
  // A file with single textures: made as it's opened, its size known now.
  for (auto it = g_served.begin(); it != g_served.end();) {
    auto& [id, served] = *it;
    if (served.pictures.empty()) {
      ++it;
      continue;
    }
    const schema::ArchiveTocEntry entry = index_entry(id);
    served.start_sector = entry.start_sector();
    served.stored_size = entry.stored_size();
    served.unpacked_size = entry.unpacked_size();
    if (served.file.path.empty() && (!served.start_sector || !served.stored_size)) {
      ITC_LOG_WARN("mods: file {} isn't in the archives: no textures replaced in it", id);
      it = g_served.erase(it);
      continue;
    }
    uint64_t size = !served.file.path.empty() ? served.file.size
                    : served.unpacked_size    ? served.unpacked_size
                                              : served.stored_size;
    for (const Picture& picture : served.pictures) {
      size += PictureBytes(picture);
    }
    if (size > 0x7FFFFFFF) {
      ITC_LOG_WARN("mods: file {}'s textures are too large together: none replaced", id);
      served.pictures.clear();
      it = served.file.path.empty() ? g_served.erase(it) : std::next(it);
      continue;
    }
    served.made_size = uint32_t(size);
    ++it;
  }
  if (g_served.empty()) {
    return;
  }
  // The paths for FindLooseFile to give, for good: queued loads keep them.
  const auto path_of = [](uint32_t id, const Served& served) {
    return served.pictures.empty() ? served.file.path
                                   : std::string(kMadePrefix) + std::to_string(id);
  };
  uint32_t bytes = 0;
  for (const auto& [id, served] : g_served) {
    bytes += uint32_t(path_of(id, served).size()) + 1;
  }
  const uint32_t room = G::load_buffer_size();
  uint32_t largest = 0;
  uint32_t at = memory::NewBlob(bytes, "ModFilePaths");
  for (auto& [id, served] : g_served) {
    const std::string path = path_of(id, served);
    const uint32_t size = served.pictures.empty() ? served.file.size : served.made_size;
    served.guest_path = at;
    for (const char c : path) {
      guest::StoreU8(at++, uint8_t(c));
    }
    guest::StoreU8(at++, 0);
    // A loose file, stored as it is.
    const schema::ArchiveTocEntry entry = index_entry(id);
    ITC_LOG_DEBUG("mods: file {} from {} ({} bytes, was {} stored, {} unpacked; {} textures)", id,
                  path, size, entry.stored_size(), entry.unpacked_size(), served.pictures.size());
    // (One that never fit isn't loaded there: the course's.)
    if (archive::AssetSize(id) < room) {
      largest = std::max(largest, size);
    }
    entry.set_start_sector(0);
    entry.set_stored_size(size);
    entry.set_unpacked_size(0);
  }
  // Most of the cars' files load into one shared buffer, sized for the game's own: made
  // again for the largest of the mods'. (Nothing is in it yet.)
  if (largest >= room) {
    const uint32_t size = (largest + 0x10000) & ~0xFFFFu;
    memory::FreePages(G::load_buffer());
    G::set_load_buffer(memory::AllocPages(size, 0x10000));
    G::set_load_buffer_size(size);
    ITC_LOG_INFO("mods: the shared load buffer made {} bytes, from {}", size, room);
  }
  game_data::SetMakeFile(&MakeFile);
  ITC_LOG_INFO("mods: {} of the game's files replaced", g_served.size());
}

uint32_t FindLooseFile(uint32_t id) {
  const auto found = g_served.find(id);
  if (found == g_served.end()) {
    return 0;
  }
  ITC_LOG_DEBUG("mods: loading file {} from {} ({} textures put in)", id,
                found->second.file.path.empty() ? "the archives" : found->second.file.path,
                found->second.pictures.size());
  return found->second.guest_path;
}

bool AnyLoaded() { return g_any_loaded; }

void Load(const std::filesystem::path& exe_dir) {
  if (!ITC_FLAG(enable_mods)) {
    return;
  }
  const std::vector<std::string> names = SplitNames(ITC_FLAG(mods));
  const std::filesystem::path folder = exe_dir / kFolder;
  game_data::SetModsRoot(exe_dir);
  std::vector<Entry> mods;
  for (const std::string& name : names) {
    mods.push_back(ReadEntry(folder, name));
  }
  size_t loaded = 0;
  for (const size_t i : LoadOrder(mods)) {
    loaded += LoadFolder(folder, mods[i]);
  }
  for (const Entry& mod : mods) {
    if (!mod.errors.empty()) {
      ITC_LOG_ERROR("mods: {} not loaded: {}", mod.name, List(mod.errors));
    }
  }
  g_any_loaded = loaded != 0;
  ITC_LOG_INFO("mods: {} of {} loaded", loaded, names.size());
}

}  // namespace mods
