#!/bin/bash
# Profiles itc-compat.exe under Wine (an attract race, 30 fps, the Windows 7
# renderer path) and names each busy thread's hottest functions with the map.
# Usage (from the repo root): itc_recomp/tools/profile_compat.sh [threads to list, default 4]
# Needs the win-amd64-cross-release-compat build and its .map, the test Wine
# prefix (itc_recomp/out/wineprefix) and perf (cycles:u, no call graphs).
# The perf data and samples go in $ITC_PROFILE_DIR, or a new temp folder.
S=${ITC_PROFILE_DIR:-$(mktemp -d)}; mkdir -p "$S"; echo "profile files: $S"
export WINEPREFIX=$PWD/itc_recomp/out/wineprefix WINEDLLOVERRIDES="mscoree,mshtml=" XDG_DATA_DIRS=/usr/local/share:/usr/share
B=itc_recomp/out/build/win-amd64-cross-release-compat; G="Z:$(pwd | tr / '\\')\\itc\\Import Tuner Challenge (USA)"
(timeout 45 wine $B/itc-compat.exe --game_data_root="$G" --log_level=info --renderer=d3d11 --d3d11_as_windows_7=true --interpolate_draw_state=false --max_fps=30 --skip_intro --attract_after_s=1 >/dev/null 2>&1 &); sleep 24
P=$(for p in $(pgrep -f "itc-compat.exe"); do echo "$(ls /proc/$p/task 2>/dev/null | wc -l) $p"; done | sort -rn | head -1 | awk '{print $2}')
perf record -q -e cycles:u -p $P -o $S/compat.perf -- sleep 10 2>/dev/null; sleep 14
BASE=$(perf script -i $S/compat.perf --show-mmap-events 2>/dev/null | grep "PERF_RECORD_MMAP" | grep -oE "\[0x[0-9a-f]+\(0x4[0-9a-f]{6}\) @ 0 00:00 0 0\]: r-xp //anon" | head -1 | grep -oE "0x[0-9a-f]+" | head -1)
perf script -i $S/compat.perf -F tid,ip 2>/dev/null > $S/compat_ips.txt
python3 -I - "$BASE" "$S/compat_ips.txt" "${1:-4}" <<'PY'
import sys, bisect, collections
sys.path.insert(0, 'itc_recomp/tools')
import crash_names
syms = crash_names.load('itc_recomp/out/build/win-amd64-cross-release-compat/itc-compat.map')
starts = [s[0] for s in syms]
base = int(sys.argv[1], 16) - 0x1000
by = collections.defaultdict(collections.Counter); total = collections.Counter()
for line in open(sys.argv[2]):
    p = line.split()
    if len(p) < 2: continue
    tid, ip = int(p[0]), int(p[1], 16)
    total[tid] += 1
    rva = ip - base
    if 0 <= rva < 0x4d00000:
        i = bisect.bisect_right(starts, rva) - 1
        by[tid][syms[i][1] if i >= 0 else '?'] += 1
    else:
        by[tid]['(outside the exe)'] += 1
print('samples, all threads:', sum(total.values()))
for tid, n in total.most_common(int(sys.argv[3])):
    print(f'== thread {tid}: {n} samples')
    for name, c in by[tid].most_common(12):
        print(f'  {100*c/n:5.1f}%  {name[:105]}')
PY
