#!/usr/bin/env python3
"""Lists the textures in Import Tuner Challenge's files, and saves them as DDS files.

  python3 textures.py 00012440.xpr                 lists them
  python3 textures.py 00012440.xpr --save folder   saves them too

It takes one or more of the game's files, already out of the archive and unpacked. The
numbers it lists are the ones BUILD.xml's <Bitmap Index="..."> takes: see file-mods.md.
Needs Python 3 and nothing else.
"""

import argparse
import os
import re
import struct
import sys

# The console's texture formats: name, block width and height, bytes a block.
FORMATS = {
    0x02: ("8-bit", 1, 1), 0x03: ("16-bit 1555", 1, 2), 0x04: ("16-bit 565", 1, 2),
    0x06: ("32-bit", 1, 4), 0x0A: ("8-bit x 2", 1, 2), 0x0F: ("16-bit 4444", 1, 2),
    0x12: ("DXT1", 4, 8), 0x13: ("DXT3", 4, 16), 0x14: ("DXT5", 4, 16), 0x31: ("BC5", 4, 16),
}
FOUR_CC = {0x12: b"DXT1", 0x13: b"DXT3", 0x14: b"DXT5", 0x31: b"BC5U"}


def big(data, at):
    return struct.unpack_from(">I", data, at)[0]


def align(value, to):
    return (value + to - 1) // to * to


def bits_for(size):
    """The power of two that holds it, as an exponent."""
    return (size - 1).bit_length()


def find_pack(data):
    """Where the file's texture pack is; None without one."""
    at = data.find(b"XPR2")
    while at >= 0:
        if at % 4 == 0 and at + 12 <= len(data) and \
                at + 12 + big(data, at + 4) + big(data, at + 8) <= len(data):
            return at
        at = data.find(b"XPR2", at + 1)
    return None


class Texture:
    def __init__(self, data, pack, index):
        header = pack + 12
        kind, place, _, name = struct.unpack_from(">4s3I", data, header + 4 + 16 * index)
        self.index = index
        end = data.find(b"\0", header + name)
        self.name = data[header + name:end].decode("ascii", "replace")
        self.usable = False
        self.width = self.height = 0
        self.format_name = "not a texture"
        if kind != b"TX2D":
            return
        w = struct.unpack_from(">6I", data, header + place + 28)
        self.format = w[1] & 0x3F
        self.format_name, self.block, self.block_bytes = FORMATS.get(
            self.format, (f"format {self.format}", 1, 0))
        self.width, self.height = (w[2] & 0x1FFF) + 1, (w[2] >> 13 & 0x1FFF) + 1
        self.tiled, self.pitch = w[0] >> 31, (w[0] >> 22 & 0x1FF) * 32
        self.swap = w[1] >> 6 & 3
        self.channels = [w[3] >> (1 + 3 * i) & 7 for i in range(4)]
        pixels = header + big(data, pack + 4)
        self.start, self.mips_start = pixels + (w[1] & 0x1FFFF000), pixels + (w[5] & 0x1FFFF000)
        # Smaller copies of it (mip levels), each half the size of the one before.
        self.levels = 1
        if w[5] & 0x1FFFF000:
            self.levels += min(w[4] >> 6 & 0xF, max(self.width, self.height).bit_length() - 1)
        # From this level on they share one tile.
        self.shared = max(bits_for(min(self.width, self.height)) - 4, 0) if w[5] & 0x800 else 99
        self.usable = (w[5] >> 9 & 3) == 1 and not w[1] & 0x400  # a plain 2D one
        if not self.usable:
            self.format_name += " (a cube or a stack: can't be replaced)"

    def place(self, level):
        """Where a level is: its start, blocks a row, and its corner in the tile it shares."""
        def stored(level):
            width = max(1 << bits_for(self.width) >> level, 1) if level else self.pitch
            height = max(1 << bits_for(self.height) >> level, 1) if level else self.height
            pitch = align(-(-width // self.block), 32)
            row = pitch * self.block_bytes
            if level and not self.tiled:
                row = align(row, 256)
            return pitch, row, align(row * align(-(-height // self.block), 32), 4096)

        own = min(level, self.shared)
        start = self.start
        if level:
            start = self.mips_start + sum(stored(i)[2] for i in range(1, own))
        pitch, row, _ = stored(own if level else 0)
        left = top = 0
        if level >= self.shared:
            wide = bits_for(self.width) > bits_for(self.height)
            step = level - self.shared
            if step < 3:
                near, far = 16 >> step, 0
            else:
                longest = max(bits_for(self.width), bits_for(self.height))
                near, far = 0, (1 << (longest - self.shared)) >> (step - 2)
            left, top = (far, near) if wide else (near, far)
        return start, pitch, row, left // self.block, top // self.block

    def blocks(self, data, level=0):
        """A level's blocks, row by row, in the PC's byte order."""
        size = self.block_bytes
        shift = size.bit_length() - 1
        columns = -(-max(self.width >> level, 1) // self.block)
        rows = -(-max(self.height >> level, 1) // self.block)
        start, pitch, row, left, top = self.place(level)
        out = bytearray()
        for y in range(top, top + rows):
            if not self.tiled:
                at = start + y * row + left * size
                out += data[at:at + columns * size]
                continue
            row_macro = (y >> 5) * (pitch >> 5)
            row_micro = (y & 0xE) << 2
            for x in range(left, left + columns):
                macro = ((x >> 5) + row_macro) << (shift + 7)
                micro = ((x & 7) + row_micro) << shift
                o = macro + ((micro & ~0xF) << 1) + (micro & 0xF) + ((y & 1) << 4)
                at = start + ((o & ~0x1FF) << 3) + ((y & 16) << 7) + ((o & 0x1C0) << 2) + \
                    (((((y & 8) >> 2) + (x >> 3)) & 3) << 6) + (o & 0x3F)
                out += data[at:at + size]
        if len(out) != columns * rows * size:
            raise ValueError("its pixels run past the end of the file")
        if self.swap == 1:
            out[0::2], out[1::2] = out[1::2], out[0::2]
        elif self.swap == 2:
            out[0::4], out[1::4], out[2::4], out[3::4] = \
                out[3::4], out[2::4], out[1::4], out[0::4]
        elif self.swap == 3:
            out[0::4], out[1::4], out[2::4], out[3::4] = \
                out[2::4], out[3::4], out[0::4], out[1::4]
        return bytes(out)

    def rgba(self, pixels):
        """An uncompressed texture's pixels as 32-bit ones."""
        count = len(pixels) // self.block_bytes
        if self.format in (0x02, 0x06, 0x0A):
            parts = [pixels[i::self.block_bytes] for i in range(self.block_bytes)]
        else:
            values = struct.unpack(f"<{count}H", pixels)
            bits = {0x03: (5, 5, 5, 1), 0x04: (5, 6, 5), 0x0F: (4, 4, 4, 4)}[self.format]
            parts, at = [], 0
            for b in bits:
                most = (1 << b) - 1
                scale = [(v * 255 + most // 2) // most for v in range(most + 1)]
                parts.append(bytes(scale[v >> at & most] for v in values))
                at += b
        out = bytearray(4 * count)
        for i, channel in enumerate(self.channels):
            if channel < 4:
                out[i::4] = parts[channel] if channel < len(parts) else bytes(count)
            else:
                out[i::4] = (b"\xFF" if channel == 5 else b"\0") * count
        return bytes(out)

    def dds(self, data):
        levels = [self.blocks(data, i) for i in range(self.levels)]
        if self.format in FOUR_CC:
            size, flags = len(levels[0]), 0x81007
            pixel_format = struct.pack("<2I4s5I", 32, 4, FOUR_CC[self.format], 0, 0, 0, 0, 0)
        else:
            levels = [self.rgba(pixels) for pixels in levels]
            size, flags = 4 * self.width, 0x100F
            pixel_format = struct.pack("<8I", 32, 0x41, 0, 32, 0xFF, 0xFF00, 0xFF0000, 0xFF000000)
        kind = 0x1000
        if self.levels > 1:
            flags, kind = flags | 0x20000, kind | 0x400008
        return b"DDS " + struct.pack("<7I44x", 124, flags, self.height, self.width, size, 0,
                                     self.levels) + \
            pixel_format + struct.pack("<5I", kind, 0, 0, 0, 0) + b"".join(levels)


def textures(data):
    pack = find_pack(data)
    if pack is None:
        return []
    return [Texture(data, pack, i) for i in range(big(data, pack + 12))]


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("files", nargs="+", metavar="file")
    parser.add_argument("--save", metavar="folder", help="save the textures there as DDS files")
    options = parser.parse_args()
    failed = False
    for path in options.files:
        with open(path, "rb") as file:
            data = file.read()
        found = textures(data)
        print(f"{path}: {len(found)} textures")
        for t in found:
            size = f"{t.width} x {t.height}"
            print(f"  {t.index:4}  {size:11}  {t.format_name:11}  {t.name}")
            if not options.save or not t.usable:
                continue
            stem = os.path.basename(path).split(".")[0]
            name = re.sub(r"[^A-Za-z0-9_-]", "_", t.name)
            try:
                if not t.block_bytes:
                    raise ValueError("its format isn't one this script reads")
                dds = t.dds(data)
            except ValueError as error:
                print(f"        not saved: {error}")
                failed = True
                continue
            os.makedirs(options.save, exist_ok=True)
            with open(os.path.join(options.save, f"{stem}_{t.index}_{name}.dds"), "wb") as file:
                file.write(dds)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
