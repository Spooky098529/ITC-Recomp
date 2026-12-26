// Loose textures (DDS files) put into one of the game's files as it's loaded, in place of
// its own (docs/data-mods.md, "Single textures"). The table of them is loader.cpp's.

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace mods {

// A DDS file a mod gives for a texture, by its number in the game's file.
struct Picture {
  uint32_t index = 0;
  std::filesystem::path file;
  std::string shown;  // for the log
  uint32_t width = 0, height = 0, levels = 1;
  uint32_t format = 0;       // the Xbox texture format's number
  uint32_t data_offset = 0;  // where its pixels start in the DDS
  bool blue_first = false;   // uncompressed, stored B, G, R, A
};

// Reads the DDS's header into `picture` (its `file` set). False, and why, for one that
// can't be used: DXT1, DXT3, DXT5, BC5 and 32-bit RGBA or BGRA textures can.
bool ReadPictureHeader(Picture* picture, std::string* error);

// The bytes the picture adds to the file it's put into.
uint32_t PictureBytes(const Picture& picture);

// Puts the pictures into `file`, one of the game's files (unpacked, whole): each one's
// pixels added at the end of the file's texture pack, its entry in the pack changed to
// them, and what follows the pack moved along. One that can't be put in is logged and
// left out, the original kept.
void PutPictures(uint32_t id, const std::vector<Picture>& pictures, std::vector<uint8_t>* file);

}  // namespace mods
