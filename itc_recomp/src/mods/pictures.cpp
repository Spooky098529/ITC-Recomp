#include "mods/pictures.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <fstream>
#include <optional>

#include "base/log.h"

namespace mods {
namespace {

// The Xbox's texture formats.
constexpr uint32_t k8888 = 0x06, kDxt1 = 0x12, kDxt3 = 0x13, kDxt5 = 0x14, kDxn = 0x31;
constexpr uint32_t kLargest = 8192;
constexpr uint32_t kPage = 4096;
constexpr uint32_t kXpr2 = 0x58505232;  // "XPR2"
constexpr uint32_t kTx2d = 0x54583244;  // "TX2D"
constexpr uint32_t kFetchAt = 28;       // a texture's fetch constant (6 words) in its header

constexpr uint32_t FourCc(const char (&text)[5]) {
  return uint32_t(uint8_t(text[0])) | uint32_t(uint8_t(text[1])) << 8 |
         uint32_t(uint8_t(text[2])) << 16 | uint32_t(uint8_t(text[3])) << 24;
}

uint32_t Little(const uint8_t* p) {
  return p[0] | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
void PutLittle(uint8_t* p, uint32_t v) {
  for (int i = 0; i < 4; i++) {
    p[i] = uint8_t(v >> (8 * i));
  }
}
uint32_t Big(const uint8_t* p) {
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}
void PutBig(uint8_t* p, uint32_t v) {
  for (int i = 0; i < 4; i++) {
    p[i] = uint8_t(v >> (24 - 8 * i));
  }
}
uint32_t Align(uint32_t v, uint32_t to) { return (v + to - 1) / to * to; }

// One level: its rows in the DDS (packed), and in the game's file (rows padded to 32
// blocks and 256 bytes, 32 of them, the whole to 4 KB; not tiled).
struct Level {
  uint32_t row_bytes, rows;
  uint32_t stored_row_bytes, stored_bytes;
};
Level LevelOf(const Picture& p, uint32_t level) {
  const uint32_t block = p.format == k8888 ? 1 : 4;
  const uint32_t bytes = p.format == k8888 ? 4 : p.format == kDxt1 ? 8 : 16;
  const auto blocks = [&](uint32_t texels) { return (texels + block - 1) / block; };
  // The levels below the first are stored as a power-of-two texture's.
  const uint32_t width = level ? std::max(std::bit_ceil(p.width) >> level, 1u) : p.width;
  const uint32_t height = level ? std::max(std::bit_ceil(p.height) >> level, 1u) : p.height;
  Level l;
  l.row_bytes = blocks(std::max(p.width >> level, 1u)) * bytes;
  l.rows = blocks(std::max(p.height >> level, 1u));
  l.stored_row_bytes = Align(Align(blocks(width), 32) * bytes, 256);
  l.stored_bytes = Align(l.stored_row_bytes * Align(blocks(height), 32), kPage);
  return l;
}

uint64_t DdsBytes(const Picture& p) {
  uint64_t bytes = 0;
  for (uint32_t i = 0; i < p.levels; i++) {
    const Level l = LevelOf(p, i);
    bytes += uint64_t(l.row_bytes) * l.rows;
  }
  return bytes;
}

// Where the file's texture pack is. Each of the game's files has one at most.
std::optional<size_t> FindPack(const std::vector<uint8_t>& file) {
  for (size_t at = 0; at + 16 <= file.size(); at += 4) {
    if (Big(&file[at]) == kXpr2 &&
        at + 12 + uint64_t(Big(&file[at + 4])) + Big(&file[at + 8]) <= file.size()) {
      return at;
    }
  }
  return std::nullopt;
}

// Moves the parts of the file that follow the pack: their places are in the list the file
// starts with (a count, then an offset each, little-endian). False if it has no such list.
bool MoveOffsets(std::vector<uint8_t>* file, size_t pack, size_t pack_end, uint32_t by) {
  const uint32_t count = pack >= 8 ? Little(file->data()) : 0;
  if (count == 0 || count > (pack - 4) / 4) {
    return false;
  }
  bool listed = false;
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t offset = Little(&(*file)[4 + 4 * i]);
    listed |= offset == pack;
    if (offset > file->size() || (offset > pack && offset < pack_end)) {
      return false;
    }
  }
  if (!listed) {
    return false;
  }
  for (uint32_t i = 0; i < count; i++) {
    uint8_t* const at = &(*file)[4 + 4 * i];
    if (Little(at) >= pack_end) {
      PutLittle(at, Little(at) + by);
    }
  }
  return true;
}

// The picture's levels as the game's file stores them, at `out` (PictureBytes, zeros).
bool ReadPixels(const Picture& p, uint8_t* out) {
  std::ifstream in(p.file, std::ios::binary);
  in.seekg(p.data_offset);
  const uint32_t swap = p.format == k8888 ? 4 : 2;  // the size of what's byte swapped
  for (uint32_t i = 0; i < p.levels; i++) {
    const Level l = LevelOf(p, i);
    for (uint32_t y = 0; y < l.rows; y++) {
      uint8_t* const row = out + size_t(y) * l.stored_row_bytes;
      if (!in.read(reinterpret_cast<char*>(row), l.row_bytes)) {
        return false;
      }
      for (uint32_t x = 0; x < l.row_bytes; x += swap) {
        std::reverse(row + x, row + x + swap);
      }
    }
    out += l.stored_bytes;
  }
  return true;
}

}  // namespace

bool ReadPictureHeader(Picture* p, std::string* error) {
  std::ifstream in(p->file, std::ios::binary | std::ios::ate);
  const uint64_t size = in ? uint64_t(in.tellg()) : 0;
  uint8_t h[148] = {};
  in.seekg(0);
  in.read(reinterpret_cast<char*>(h), std::streamsize(std::min<uint64_t>(size, sizeof(h))));
  if (!in || size < 128 || Little(h) != FourCc("DDS ") || Little(h + 4) != 124) {
    *error = "it isn't a DDS file";
    return false;
  }
  p->height = Little(h + 12);
  p->width = Little(h + 16);
  p->levels = std::max(Little(h + 28), 1u);
  p->data_offset = 128;
  if (Little(h + 112) & 0x20FE00) {  // a cube map's faces, or a volume
    *error = "it's a cube map or a volume texture";
    return false;
  }
  const uint32_t flags = Little(h + 80), four_cc = Little(h + 84);
  p->format = 0;
  if ((flags & 4) && four_cc == FourCc("DX10")) {
    p->data_offset = 148;
    const uint32_t dxgi = Little(h + 128);
    if (size < 148 || Little(h + 132) != 3 || (Little(h + 136) & 4) || Little(h + 140) != 1) {
      *error = "it isn't a plain 2D texture";
      return false;
    }
    switch (dxgi) {
      case 28: case 29: p->format = k8888; break;                        // RGBA
      case 87: case 91: p->format = k8888; p->blue_first = true; break;  // BGRA
      case 71: case 72: p->format = kDxt1; break;
      case 74: case 75: p->format = kDxt3; break;
      case 77: case 78: p->format = kDxt5; break;
      case 83: p->format = kDxn; break;
      case 98: case 99:
        *error = "it's BC7, which the game's files can't hold: save it as DXT5 (BC3)";
        return false;
      default: break;
    }
  } else if (flags & 4) {
    p->format = four_cc == FourCc("DXT1")   ? kDxt1
                : four_cc == FourCc("DXT3") ? kDxt3
                : four_cc == FourCc("DXT5") ? kDxt5
                : four_cc == FourCc("ATI2") || four_cc == FourCc("BC5U") ? kDxn
                                                                         : 0;
  } else if ((flags & 0x40) && Little(h + 88) == 32 && Little(h + 96) == 0xFF00 &&
             Little(h + 104) == 0xFF000000) {
    const uint32_t red = Little(h + 92), blue = Little(h + 100);
    if ((red == 0xFF && blue == 0xFF0000) || (red == 0xFF0000 && blue == 0xFF)) {
      p->format = k8888;
      p->blue_first = blue == 0xFF;
    }
  }
  if (!p->format) {
    *error = "its format isn't one the game takes (DXT1, DXT3, DXT5, BC5, or 32-bit with alpha)";
    return false;
  }
  if (!p->width || !p->height || p->width > kLargest || p->height > kLargest) {
    *error = "its size isn't 1 to 8192";
    return false;
  }
  if (p->format != k8888 && (p->width % 4 || p->height % 4)) {
    *error = "a compressed texture's width and height must be multiples of 4";
    return false;
  }
  p->levels = std::min(p->levels, uint32_t(std::bit_width(std::max(p->width, p->height))));
  if (p->data_offset + DdsBytes(*p) > size) {
    *error = "it's cut short";
    return false;
  }
  return true;
}

uint32_t PictureBytes(const Picture& picture) {
  uint32_t bytes = 0;
  for (uint32_t i = 0; i < picture.levels; i++) {
    bytes += LevelOf(picture, i).stored_bytes;
  }
  return bytes;
}

void PutPictures(uint32_t id, const std::vector<Picture>& pictures, std::vector<uint8_t>* file) {
  const auto pack = FindPack(*file);
  if (!pack) {
    ITC_LOG_WARN("mods: file {} has no textures: none replaced in it", id);
    return;
  }
  const uint32_t header_bytes = Big(&(*file)[*pack + 4]), data_bytes = Big(&(*file)[*pack + 8]);
  const size_t header = *pack + 12;  // its texture count, then 16 bytes a texture
  const size_t pack_end = header + header_bytes + data_bytes;
  const uint32_t count = header_bytes >= 4 ? Big(&(*file)[header]) : 0;
  if (data_bytes % kPage || count > (header_bytes - 4) / 16) {
    ITC_LOG_WARN("mods: file {}'s textures aren't laid out as the game's: none replaced", id);
    return;
  }
  // Each picture's pixels, and its entry changed once they're known to be good.
  std::vector<uint8_t> added;
  for (const Picture& p : pictures) {
    const auto left_out = [&](const std::string& why) {
      ITC_LOG_WARN("mods: {} left out: {}", p.shown, why);
    };
    if (p.index >= count) {
      left_out("file " + std::to_string(id) + " has " + std::to_string(count) +
               " textures (from 0), and adding more isn't supported");
      continue;
    }
    const uint8_t* const record = &(*file)[header + 4 + 16 * size_t(p.index)];
    const uint32_t texture = Big(record + 4);
    if (Big(record) != kTx2d || texture > header_bytes ||
        header_bytes - texture < kFetchAt + 24) {
      left_out("the texture it replaces isn't a 2D one");
      continue;
    }
    uint8_t* const fetch = &(*file)[header + texture + kFetchAt];
    uint32_t w[6];
    for (int i = 0; i < 6; i++) {
      w[i] = Big(fetch + 4 * i);
    }
    if (((w[5] >> 9) & 3) != 1 || (w[1] & 0x400)) {  // the dimension; stacked
      left_out("the texture it replaces isn't a 2D one");
      continue;
    }
    const size_t start = added.size();
    added.resize(start + PictureBytes(p));
    if (!ReadPixels(p, added.data() + start)) {
      added.resize(start);
      left_out("it can't be read");
      continue;
    }
    const uint32_t at = data_bytes + uint32_t(start);
    const Level first = LevelOf(p, 0);
    const uint32_t pitch = first.stored_row_bytes /
                           (p.format == k8888 ? 4 : p.format == kDxt1 ? 8 : 16) *
                           (p.format == k8888 ? 1 : 4);
    w[0] = (w[0] & 0x003FFFFF) | (pitch / 32) << 22;  // not tiled
    w[1] = (w[1] & 0xF00) | at | (p.format == k8888 ? 2u : 1u) << 6 | p.format;
    w[2] = (p.width - 1) | (p.height - 1) << 13;
    w[3] = (w[3] & ~0x1FFEu) | (p.blue_first ? 03012u : 03210u) << 1;  // which channel is which
    w[4] = (w[4] & ~0x3FCu) | (p.levels - 1) << 6;
    w[5] = (w[5] & 0x7FF) | (p.levels > 1 ? at + first.stored_bytes : 0);
    for (int i = 0; i < 6; i++) {
      PutBig(fetch + 4 * i, w[i]);
    }
    ITC_LOG_DEBUG("mods: file {} texture {}: {} ({}x{}, {} levels)", id, p.index, p.shown,
                  p.width, p.height, p.levels);
  }
  if (added.empty()) {
    return;
  }
  // A plain pack or a menu screen has nothing after the pack but padding.
  if (file->size() - pack_end >= 16 &&
      !MoveOffsets(file, *pack, pack_end, uint32_t(added.size()))) {
    ITC_LOG_WARN("mods: file {}: what follows its textures can't be found: it may not work", id);
  }
  PutBig(&(*file)[*pack + 8], data_bytes + uint32_t(added.size()));
  file->insert(file->begin() + std::ptrdiff_t(pack_end), added.begin(), added.end());
}

}  // namespace mods
