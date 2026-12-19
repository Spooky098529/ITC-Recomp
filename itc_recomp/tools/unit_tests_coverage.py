#!/usr/bin/env python3
"""The unit tests' uncovered lines and branches, function by function
(docs/archived_docs/unit-tests.md, "Reading the coverage").

    unit_tests_coverage.py <llvm-cov export JSON> <repo-relative prefix>... > out.txt

Reads `llvm-cov export -format=text`'s JSON (unit_tests.sh writes it) and
lists, for each function in a file under one of the prefixes (paths from
itc_recomp/, such as src/car_physics/ or src/vehicle/vehicle.cpp), the
lines the tests never ran (as llvm-cov counts lines: its segments) and the
branches with an outcome never taken. Functions fully covered are left out;
functions never called are listed by name only. unit_tests.sh runs it.
"""

import json
import os
import subprocess
import sys


def demangle(names):
    tool = None
    for candidate in ("llvm-cxxfilt", "c++filt"):
        if subprocess.run(["which", candidate], capture_output=True).returncode == 0:
            tool = candidate
            break
    if tool is None:
        return {n: n for n in names}
    out = subprocess.run([tool], input="\n".join(names), capture_output=True, text=True).stdout
    return dict(zip(names, out.splitlines()))


def line_counts(segments):
    """Line -> execution count (None: not code), as llvm-cov's
    LineCoverageStats works it out from a file's segments."""
    # segment: [line, col, count, has_count, is_region_entry, is_gap_region]
    by_line = {}
    for s in segments:
        by_line.setdefault(s[0], []).append(s)
    counts = {}
    if not segments:
        return counts
    wrapped = None
    last_line = segments[-1][0]
    for line in range(segments[0][0], last_line + 1):
        on_line = by_line.get(line, [])
        starts = [s for s in on_line if s[3] and s[4] and not s[5]]
        skipped = bool(on_line) and not on_line[0][3] and on_line[0][4]
        mapped = not skipped and ((wrapped is not None and wrapped[3]) or len(starts) > 0)
        if mapped:
            count = wrapped[2] if wrapped is not None else 0
            for s in starts:
                count = max(count, s[2])
            counts[line] = count
        if on_line:
            wrapped = on_line[-1]
    return counts


def ranges(lines):
    out = []
    for line in sorted(lines):
        if out and out[-1][1] == line - 1:
            out[-1][1] = line
        else:
            out.append([line, line])
    return ", ".join(f"{a}" if a == b else f"{a}-{b}" for a, b in out)


def relative(path, root):
    path = os.path.normpath(path)
    return os.path.relpath(path, root) if path.startswith(root) else path


def main():
    if len(sys.argv) < 3:
        print(__doc__, file=sys.stderr)
        return 2
    data = json.load(open(sys.argv[1]))["data"][0]
    prefixes = sys.argv[2:]
    root = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))

    def wanted(path):
        rel = relative(path, root)
        return any(rel.startswith(p) for p in prefixes)

    files = {}
    for f in data["files"]:
        if wanted(f["filename"]):
            files[os.path.normpath(f["filename"])] = line_counts(f["segments"])

    functions = []
    for fn in data["functions"]:
        filenames = [os.path.normpath(n) for n in fn["filenames"]]
        if not filenames or filenames[0] not in files:
            continue
        # The function's own lines: its regions in its own file (file 0).
        own = [r for r in fn["regions"] if r[5] == 0 and r[7] == 0]
        if not own:
            continue
        first = min(r[0] for r in own)
        last = max(r[2] for r in own)
        functions.append((filenames[0], first, last, fn))

    names = demangle([fn["name"] for _, _, _, fn in functions])
    out_by_file = {}
    for path, first, last, fn in functions:
        counts = files[path]
        name = names.get(fn["name"], fn["name"])
        if fn["count"] == 0:
            out_by_file.setdefault(path, []).append((first, f"  {first}: {name}: never called"))
            continue
        uncovered = [l for l in range(first, last + 1) if counts.get(l) == 0]
        missed = []
        for b in fn.get("branches", []):
            # branch: [line, col, end_line, end_col, true, false, file, expanded, kind]
            if b[6] != 0:
                continue
            if b[4] == 0 and b[5] == 0:
                missed.append(f"{b[0]}:{b[1]} never reached")
            elif b[4] == 0:
                missed.append(f"{b[0]}:{b[1]} never true")
            elif b[5] == 0:
                missed.append(f"{b[0]}:{b[1]} never false")
        if not uncovered and not missed:
            continue
        lines = [f"  {first}: {name}"]
        if uncovered:
            lines.append(f"      lines never run ({len(uncovered)}): {ranges(uncovered)}")
        if missed:
            lines.append(f"      branches ({len(missed)}): " + "; ".join(missed))
        out_by_file.setdefault(path, []).append((first, "\n".join(lines)))

    for path in sorted(out_by_file):
        print(relative(path, root))
        for _, text in sorted(out_by_file[path]):
            print(text)
        print()
    return 0


if __name__ == "__main__":
    sys.exit(main())
