#!/usr/bin/env python3
"""Compares two frame dump images (PFM, from --native_renderer_dump): the mean
absolute difference and the share of pixels differing by more than 1/255.

  python3 itc_recomp/tools/compare_pfm.py <a.pfm> <b.pfm>

Dumps of the same race tick (--native_renderer_dump_at_tick) from two builds
should match up to the in-between frame's amount (~0.0001 mean)."""
import sys

import numpy as np


def load(path):
    with open(path, "rb") as f:
        kind = f.readline().strip()
        width, height = map(int, f.readline().split())
        scale = float(f.readline())
        channels = 3 if kind == b"PF" else 1
        data = np.frombuffer(f.read(), dtype="<f4" if scale < 0 else ">f4")
    return data.reshape(height, width, channels)[::-1]


a, b = load(sys.argv[1]), load(sys.argv[2])
diff = np.abs(a - b)
print("mean abs diff %.6f, pixels differing >1/255: %.4f"
      % (float(diff.mean()), float((diff.max(axis=2) > 1 / 255).mean())))
