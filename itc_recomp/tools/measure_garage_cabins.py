#!/usr/bin/env python3
"""How bright each car's cockpit cabin is against the garage's, for the VR renderer's splice of the two
(src/vr/garage_cabin.cpp, kBrightness): the two are nearly the same mesh with textures of their own,
<car>_inte_on and <car>_inte_off, so their triangles are sampled where they're in the same place and
the brightness summed by area, below the roof (which some cockpits shade with a layer of its own).

Needs numpy and the asset cache (docs/asset-cache.md). Run from the repo root:
  itc_recomp/tools/measure_garage_cabins.py [the cache/assets folder]
"""
import multiprocessing
import os
import re
import struct
import sys

import numpy as np

FOLDER = sys.argv[1] if len(sys.argv) > 1 else "itc_recomp/out/build/linux-amd64-release/cache/assets"
INDEX = open(FOLDER + "/index.bin", "rb").read()
DATA = os.open(FOLDER + "/build.bin", os.O_RDONLY)
CARS = 45
GARAGE, COCKPIT = (891, 226, 219 + 2), (19926, 55, 49 + 2)  # first file, files a car, the cabin's
ROOF = 0.95  # garage_cabin.cpp's kRoof


def asset(i):
    offset, size = struct.unpack_from("<QI", INDEX, 64 + 32 * i)
    return os.pread(DATA, size, offset)


def word(d, at):
    return struct.unpack_from(">I", d, at)[0]


def textures(d):
    out = []
    for k in range(word(d, 12)):
        header, name = word(d, 20 + 16 * k), word(d, 28 + 16 * k)
        out.append((d[12 + name:12 + name + 60].split(b"\0")[0].decode("latin1"),
                    struct.unpack_from(">13I", d, 12 + header)))
    return out


def tiled(w, h, log):
    x, y = np.meshgrid(np.arange(w), np.arange(h))
    macro = ((x >> 5) + (y >> 5) * ((w + 31) // 32)) << (log + 7)
    o = macro + (((x & 7) + ((y & 0xE) << 2)) << log)
    o = macro + (((o - macro) & ~0xF) << 1) + ((o - macro) & 0xF) + ((y & 1) << 4)
    at = ((o & ~0x1FF) << 3) + ((y & 16) << 7) + ((o & 0x1C0) << 2)
    return ((at + (((((y & 8) >> 2) + (x >> 3)) & 3) << 6) + (o & 0x3F)) >> log).reshape(-1)


def brightness(d, header):
    """A DXT texture's, a value a block."""
    kind = header[8] & 0x3F
    log = {0x12: 3, 0x13: 4, 0x14: 4}[kind]
    w, h = ((header[9] & 0x1FFF) + 1) // 4, ((header[9] >> 13 & 0x1FFF) + 1) // 4
    blocks = np.frombuffer(d, np.uint8, (w * h) << log, 12 + word(d, 4) + (header[8] & ~0xFFF))
    blocks = blocks.reshape(-1, 1 << log)
    if d[:4] == b"XPR2":  # as the disc has it, not converted by the cache
        blocks = blocks[tiled(w, h, log)].reshape(-1, 2)[:, ::-1].reshape(-1, 1 << log)
    blocks = blocks[:, -8:]
    ends = blocks[:, :4].copy().view("<u2").astype(int)
    a, b = (np.stack([(c >> 11) / 31, (c >> 5 & 63) / 63, (c & 31) / 31], -1) @ [.299, .587, .114]
            for c in ends.T)
    four = (ends[:, 0] > ends[:, 1]) | (log == 4)
    palette = np.stack([a, b, np.where(four, (2 * a + b) / 3, (a + b) / 2),
                        np.where(four, (a + 2 * b) / 3, 0)], -1)
    texels = blocks[:, 4:].copy().view("<u4") >> (2 * np.arange(16, dtype=np.uint32)) & 3
    return np.take_along_axis(palette, texels.astype(int), 1).mean(1).reshape(h, w)


def cabin(d, interiors):
    """Its triangles' middles, normals, texture coordinates and areas, those with an interior texture."""
    shape = word(d, 0x1C)
    count = word(d, shape + 0xF0)
    colors_uvs, positions, normals = (word(d, shape + 0x180 + 4 * i) for i in range(3))
    p = np.frombuffer(d, ">f4", 3 * count, positions).reshape(-1, 3).astype(float)
    uv = np.frombuffer(d, ">f2", 4 * count, colors_uvs).reshape(-1, 4)[:, 2:].astype(float)
    n = np.frombuffer(d, ">f2", 4 * count, normals).reshape(-1, 4)[:, :3].astype(float)
    triangles = []
    materials = word(d, shape + 0x18C)
    for j in range(word(d, materials)):
        r = materials + 16 + 512 * j
        if not word(d, r + 128) or not (word(d, r + 408) == 3 or word(d, r + 176) in interiors):
            continue
        i = np.frombuffer(d, ">u2", word(d, r + 340), word(d, r + 376) & ~3).astype(int)
        t = i[:len(i) // 3 * 3].reshape(-1, 3) if word(d, r + 348) == 4 else \
            np.stack([i[:-2], i[1:-1], i[2:]], 1)
        triangles.append(t[(t < count).all(1)])
    t = np.concatenate(triangles)
    area = np.linalg.norm(np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]), axis=1) / 2
    t, area = t[area > 0], area[area > 0]
    return p[t].mean(1), np.nan_to_num(n[t].mean(1)), np.nan_to_num(uv[t].mean(1)), area


def own_texture(d):
    """The texture its largest material names, where none takes the car's chosen one (category 3)."""
    materials = word(d, word(d, 0x1C) + 0x18C)
    records = [materials + 16 + 512 * j for j in range(word(d, materials))]
    if any(word(d, r + 408) == 3 for r in records):
        return None
    drawn = max((r for r in records if word(d, r + 128)), key=lambda r: word(d, r + 340))
    return word(d, drawn + 176)


def sample(lit, uv):
    at = (uv % 1 * [lit.shape[1], lit.shape[0]]).astype(int)
    return lit[np.minimum(at[:, 1], lit.shape[0] - 1), np.minimum(at[:, 0], lit.shape[1] - 1)]


def measure(car):
    try:
        sides = []
        for (first, files, part), kind in ((GARAGE, "off"), (COCKPIT, "on")):
            xpr = asset(first + files * car)
            found = {}
            for k, (name, header) in enumerate(textures(xpr)):
                m = re.search(r"_inter?_" + kind + r"_?(?:0(\d))?$", name)
                if m:
                    found.setdefault(int(m[1] or 0), (k, header, name))
            own = own_texture(asset(first + files * car + part))
            if own is not None and (kind == "on" or len(sides) == 0) and not any(
                    k == own for k, _, _ in found.values()):
                name, header = textures(xpr)[own]
                found = {0: (own, header, name)}
            if not found:
                return car, "no interior texture: " + " ".join(n for n, _ in textures(xpr))[:150]
            sides.append((xpr, found, cabin(asset(first + files * car + part),
                                            {k for k, _, _ in found.values()})))
        (gx, gt, g), (cx, ct, c) = sides
        low = g[0][:, 1] < ROOF
        g = [a[low] for a in g]
        a, b = (np.c_[s[0], s[1] * .1].astype(np.float32) for s in (g, c))
        near = np.empty(len(a), int)
        far = np.empty(len(a))
        for i in range(0, len(a), 256):
            d2 = (a[i:i + 256] ** 2).sum(1)[:, None] + (b ** 2).sum(1) - 2 * a[i:i + 256] @ b.T
            near[i:i + 256], far[i:i + 256] = d2.argmin(1), d2.min(1)
        ok = far < .03 ** 2
        out = {}
        for v in sorted(gt.keys() & ct.keys()):
            lg, lc = sample(brightness(gx, gt[v][1]), g[2]), sample(brightness(cx, ct[v][1]), c[2][near])
            out[v] = (lc * g[3])[ok].sum() / (lg * g[3])[ok].sum()
            if out[v] > 1.1:  # not the same parts of the textures: by all of them
                out[v] = brightness(cx, ct[v][1]).mean() / brightness(gx, gt[v][1]).mean()
            out[v] = min(max(out[v], .1), 1.0)
        return car, (gt[min(gt)][2], out, g[3][ok].sum() / g[3].sum(), c[0][:, 0].min(), g[0][:, 0].min())
    except Exception as e:
        return car, repr(e)


if __name__ == "__main__":
    numbers = []
    with multiprocessing.get_context("fork").Pool(min(8, os.cpu_count() // 2)) as pool:
        for car, r in pool.imap(measure, range(CARS)):
            if isinstance(r, str):
                print(f"{car:2} {r}")
                numbers.append([1.0] * 6)
                continue
            name, out, matched, cockpit_end, garage_end = r
            print(f"{car:2} {name:20} {' '.join(f'{v}:{x:.2f}' for v, x in out.items())}  "
                  f"({matched:.0%} matched; the cockpit's ends at {cockpit_end:.2f}, the garage's {garage_end:.2f})")
            first = next(iter(out.values()), 1.0)
            numbers.append([out.get(v, first) for v in range(6)])
    for car, row in enumerate(numbers):  # kBrightness
        print("    {" + ", ".join(f"{x:.2f}f" for x in row) + "},")
