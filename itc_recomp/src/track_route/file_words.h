// The route file's host-order copy (docs/archived_docs/hot-path-host-order.md, wave B).
// The route file (TrackRouteFile, [kRoute + 0]) is a blob in the 360's byte
// order, written only while it loads (TrackRoute::OnLoaded relocates its
// tables and applies the race's route bits) and read every tick by the
// track positions, the AI drivers, the TV camera and the race code. Its
// words in host order, copied once at OnLoaded's end (FileCopyMake) and
// dropped where the file goes (TrackRoute::Prepare and Free: FileCopyDrop),
// are what the native readers read (FileU32 and the like): the blob's
// values, without a byte swap or the blob lookup. A halfword or byte comes
// out of its word by a shift (the 360's byte order within the word). An
// address outside the copy (no copy made: the lifted OnLoaded; or not the
// file's) reads the blob as before (plain::'s loads), so the values are the
// same either way. The blob stays for the lifted readers.

#pragma once

#include "track_collision/track_collision.h"

#include <atomic>
#include <bit>
#include <cstdint>
#include <memory>

namespace track_route {

// The file's words, in host order.
struct FileCopy {
  uint32_t base = 0;  // the file's address
  uint32_t size = 0;  // the bytes covered (whole words)
  std::unique_ptr<uint32_t[]> words;
};

// The copy of the loaded file, or nullptr. Made on the archive's loader
// thread (release), read and dropped on the main thread; a copy replaced or
// dropped is deleted only at the change after (track_route.cpp).
extern std::atomic<const FileCopy*> g_file_copy;

// Copies the file at `file` (the blob's words from there to its end), in
// place of any copy before. Not a blob: no copy.
void FileCopyMake(uint32_t file);
// Drops the copy.
void FileCopyDrop();

// The copy's word holding `address` (aligned to `width`, 1, 2 or 4), or
// nullptr when the copy doesn't hold it.
[[gnu::always_inline]] inline const uint32_t* FileWordAt(uint32_t address, uint32_t width) {
  const FileCopy* copy = g_file_copy.load(std::memory_order_acquire);
  if (copy == nullptr) {
    return nullptr;
  }
  const uint32_t offset = address - copy->base;
  if (offset >= copy->size || (address & (width - 1)) != 0) {
    return nullptr;
  }
  return &copy->words[offset >> 2];
}

// guest::LoadU32, LoadU16, LoadU8 and LoadFloat of the route file's bytes.
[[gnu::always_inline]] inline uint32_t FileU32(uint32_t address) {
  if (const uint32_t* word = FileWordAt(address, 4)) [[likely]] {
    return *word;
  }
  return track_collision::plain::LoadU32(address);
}
[[gnu::always_inline]] inline uint16_t FileU16(uint32_t address) {
  if (const uint32_t* word = FileWordAt(address, 2)) [[likely]] {
    return uint16_t((address & 2) != 0 ? *word : *word >> 16);
  }
  return track_collision::plain::LoadU16(address);
}
[[gnu::always_inline]] inline uint8_t FileU8(uint32_t address) {
  if (const uint32_t* word = FileWordAt(address, 1)) [[likely]] {
    return uint8_t(*word >> (24 - 8 * (address & 3)));
  }
  return track_collision::plain::LoadU8(address);
}
[[gnu::always_inline]] inline float FileFloat(uint32_t address) {
  return std::bit_cast<float>(FileU32(address));
}

}  // namespace track_route
